/* Kernel semaphores: 32-bit IDs, counted tokens and FIFO waiters.
 * Priority-ordered semaphores are approximated by FIFO order. */
#define _GNU_SOURCE
#include "runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <errno.h>
#include <time.h>
#define ERR(n) ((int32_t)(UINT32_C(0x80020000)|(n)))
typedef struct Waiter {
    int32_t need, result;
    int done;
    int polling;
    unsigned notified;
    uint64_t granted;
    pthread_cond_t event;
    struct Waiter *next;
} Waiter;
typedef struct Sema {
    uint32_t id, attr;
    int32_t count, initial, maximum;
    unsigned active;
    int deleted;
    Waiter *first;
    struct Sema *next;
} Sema;
/* One lock per registry chain, shared by condition waits, cancellation and
 * deletion. Select the layout once, before publishing the first handle. */
enum { HandleBuckets = 256 };
typedef struct {
    _Alignas(64) pthread_mutex_t guard;
    size_t created, deleted, acquired, signaled, timed_out;
} Chain;
static Chain chains[2*HandleBuckets];
static pthread_mutex_t id_guard=PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t locks_once=PTHREAD_ONCE_INIT;
static int split,trace_sema,profile_sync;
static void host_check(int);
static void init_locks(void) {
    const char *opt=getenv("BB_ER_SYNC171");
    split=opt && strcmp(opt,"1")==0;
    const char *profile=getenv("BB_ER_SYNC_STATS171");
    profile_sync=profile && *profile=='1';
    trace_sema=getenv("BB_TRACE_SEMA")!=NULL;
    for (unsigned i=0;i<(split ? 2*HandleBuckets : 1);i++)
        host_check(pthread_mutex_init(&chains[i].guard,NULL));
}
static Chain *acquire_chain(unsigned group,uint64_t id) {
    pthread_once(&locks_once,init_locks);
    Chain *c=&chains[split ? group*HandleBuckets+(id%HandleBuckets) : 0];
    pthread_mutex_lock(&c->guard);
    return c;
}
static Sema *registry[HandleBuckets];
static uint32_t next_id=1;
static Sema *find(uint32_t id) {
    for (Sema *s=registry[id % HandleBuckets];s;s=s->next) if (s->id==id) return s;
    return NULL;
}
static void host_check(int e) {
    if (e) { fprintf(stderr,"STOP: semaphore host error %d\n",e); exit(21); }
}
/* Waits use this clock for their deadlines. winpthreads condition variables accept only
 * CLOCK_REALTIME (pthread_condattr_setclock(CLOCK_MONOTONIC) fails with EINVAL). */
#ifdef _WIN32
#define WAIT_CLOCK CLOCK_REALTIME
#else
#define WAIT_CLOCK CLOCK_MONOTONIC
#endif
static uint64_t now_ns(void) {
    struct timespec t;
    if (clock_gettime(WAIT_CLOCK,&t)) { perror("clock_gettime"); exit(1); }
    return (uint64_t)t.tv_sec*1000000000+(uint64_t)t.tv_nsec;
}
/* Count successful blocking handoffs only. The signal-to-resume interval
 * is nested in the wait and includes time re-acquiring the registry lock.
 * Never print or read a thread name while holding the registry lock. */
static void sample_handoff(unsigned kind,uint64_t start,uint64_t granted,uint64_t resumed) {
    if (!granted || granted<start || resumed<granted) return;
    static __thread struct {
        uint64_t start,wait[2],resume[2],peak;
        unsigned count[2];
    } stats;
    if (!stats.start) stats.start=start;
    stats.wait[kind]+=resumed-start;
    stats.resume[kind]+=resumed-granted;
    if (resumed-granted>stats.peak) stats.peak=resumed-granted;
    ++stats.count[kind];
    if (resumed-stats.start<5000000000ull) return;
    char name[32]="unknown";
#if defined(__linux__)
    pthread_getname_np(pthread_self(),name,sizeof(name));
#endif
    printf("ER171 split=%d thread=%s seconds=%.3f sem=%u flag=%u semWaitUs=%llu flagWaitUs=%llu "
           "semResumeUs=%llu flagResumeUs=%llu maxResumeUs=%llu\n",split,name,
           (resumed-stats.start)/1e9,stats.count[0],stats.count[1],
           (unsigned long long)(stats.wait[0]/1000),(unsigned long long)(stats.wait[1]/1000),
           (unsigned long long)(stats.resume[0]/1000),(unsigned long long)(stats.resume[1]/1000),
           (unsigned long long)(stats.peak/1000));
    memset(&stats,0,sizeof(stats));
}
static ABI int32_t sem_create(uint32_t *out,const char *name,uint32_t attr,
                              int32_t initial,int32_t maximum,const void *options) {
    if (!out || !name || attr>2 || initial<0 || maximum<=0 || initial>maximum) return ERR(22);
    if (options) { fputs("STOP: semaphore options are not implemented\n",stderr); exit(21); }
    Sema *s=calloc(1,sizeof(*s));
    if (!s) return ERR(12);
    pthread_mutex_lock(&id_guard);
    if (next_id==UINT32_MAX) { pthread_mutex_unlock(&id_guard); free(s); return ERR(28); }
    s->id=next_id++;
    pthread_mutex_unlock(&id_guard);
    Chain *chain=acquire_chain(0,s->id);
    s->attr=attr; s->count=s->initial=initial; s->maximum=maximum;
    s->next=registry[s->id % HandleBuckets]; registry[s->id % HandleBuckets]=s; *out=s->id; ++chain->created;
    if (strcmp(name,"POSIX") || trace_sema)
        printf("Runtime: semaphore id=%u, attr=%u, initial=%d, max=%d\n",s->id,attr,initial,maximum);
    pthread_mutex_unlock(&chain->guard);
    return 0;
}
// Bound active waiting per thread, including all semaphore and flag IDs.
// Back off independently for slow producers of each kind. A cold or
// stalled worker must not consume the budget for short acknowledgments.
enum ProbeKind { Binary, Single, Group, Event };
typedef struct {
    uint64_t reset,spent;
    unsigned misses[4],skip[4];
} HandoffBudget;
static __thread HandoffBudget handoff;

static int can_probe(uint64_t start, enum ProbeKind kind) {
    if (start >= handoff.reset) {
        handoff.reset=start+32000000;
        handoff.spent=0;
    }
    if (handoff.skip[kind]) {
        --handoff.skip[kind];
        return 0;
    }
    return handoff.spent < ((kind==Binary || kind==Event) ? 160000u : 1250000u);
}

// Caller holds the bucket lock and has linked a live stack waiter. The
// notifier observes polling under that same lock. Recheck done on return.
static void probe(Chain *chain, int *polling, unsigned *notified,
                  uint64_t start, enum ProbeKind kind) {
    static const unsigned duration[]={4000,24000,10000,4000};
    *polling=1;
    pthread_mutex_unlock(&chain->guard);
    do {
        if (__atomic_load_n(notified,__ATOMIC_ACQUIRE)) break;
#if defined(__aarch64__)
        __asm__ volatile("yield");
#elif defined(__x86_64__)
        __asm__ volatile("pause");
#endif
    } while (now_ns()-start<duration[kind]);
    handoff.spent+=now_ns()-start;
    if (__atomic_load_n(notified,__ATOMIC_ACQUIRE)) {
        handoff.misses[kind]=0;
    } else if (++handoff.misses[kind]==3) {
        handoff.misses[kind]=0;
        handoff.skip[kind]=8;
    }
    pthread_mutex_lock(&chain->guard);
    *polling=0;
}
static void notify_grant(Waiter *w) {
    if (w->polling) __atomic_store_n(&w->notified,1,__ATOMIC_RELEASE);
    else host_check(pthread_cond_signal(&w->event));
}
static int32_t wait_count(uint32_t id,int32_t need,uint32_t *timeout,int block,
                          const struct timespec *absolute) {
    Chain *chain=acquire_chain(0,id);
    Sema *s=find(id);
    int32_t result=0;
    uint64_t began=0,granted=0,resumed=0;
    if (!s) result=ERR(3);
    else if (need<=0 || need>s->maximum) result=ERR(22);
    else if (s->count>=need) { s->count-=need; ++chain->acquired; }
    else if (!block) result=ERR(16);
    else if (timeout && !*timeout) { result=ERR(60); ++chain->timed_out; }
    else {
        /* Priority-ordered semaphores (attr 2) are served FIFO: there is no
           PS4 priority scheduler, host threads run at equal priority. */
        if (trace_sema) fprintf(stderr,"Runtime: blocking wait on semaphore %u (need %d, count %d)\n",id,need,s->count); /* deadlock diagnosis */
        Waiter w={.need=need};
        if (!timeout && !absolute) {
            host_check(pthread_cond_init(&w.event,NULL));
        } else {
            pthread_condattr_t attr;
            host_check(pthread_condattr_init(&attr));
            host_check(pthread_condattr_setclock(&attr,absolute ? CLOCK_REALTIME : WAIT_CLOCK));
            host_check(pthread_cond_init(&w.event,&attr));
            host_check(pthread_condattr_destroy(&attr));
        }
        Waiter **tail=&s->first;
        while (*tail) tail=&(*tail)->next;
        *tail=&w; ++s->active;
        uint64_t deadline=timeout ? now_ns()+(uint64_t)*timeout*1000 : 0;
        struct timespec end=absolute ? *absolute
            : (struct timespec){.tv_sec=(time_t)(deadline/1000000000),.tv_nsec=(long)(deadline%1000000000)};
        if (profile_sync) began=now_ns();
        if (split && !timeout && !absolute) {
            enum ProbeKind kind=s->maximum==1 ? Binary : need==1 ? Single : Group;
            uint64_t start=now_ns();
            if (can_probe(start,kind)) probe(chain,&w.polling,&w.notified,start,kind);
        }
        while (!w.done) {
            int e=(timeout || absolute) ? pthread_cond_timedwait(&w.event,&chain->guard,&end)
                                       : pthread_cond_wait(&w.event,&chain->guard);
            if (e==ETIMEDOUT && !w.done) {
                Waiter **p=&s->first;
                while (*p!=&w) p=&(*p)->next;
                *p=w.next; w.result=ERR(60); w.done=1; ++chain->timed_out;
            } else if (e!=ETIMEDOUT) host_check(e);
        }
        if (profile_sync && w.granted) { granted=w.granted; resumed=now_ns(); }
        result=w.result;
        if (!result) ++chain->acquired;
        if (timeout) {
            uint64_t now=now_ns();
            *timeout=result ? 0 : (uint32_t)(now>=deadline ? 0 : (deadline-now)/1000);
        }
        host_check(pthread_cond_destroy(&w.event));
        if (!--s->active && s->deleted) free(s);
    }
    pthread_mutex_unlock(&chain->guard);
    if (granted) sample_handoff(0,began,granted,resumed);
    return result;
}
static ABI int32_t sem_wait(uint32_t id,int32_t need,uint32_t *timeout) { return wait_count(id,need,timeout,1,NULL); }
static ABI int32_t sem_poll(uint32_t id,int32_t need) { return wait_count(id,need,NULL,0,NULL); }
static ABI int32_t sem_signal(uint32_t id,int32_t count) {
    Chain *chain=acquire_chain(0,id);
    Sema *s=find(id);
    int32_t result=0;
    if (!s) result=ERR(3);
    else if (count<=0 || count>s->maximum-s->count) result=ERR(22);
    else {
        s->count+=count; ++chain->signaled;
        Waiter **p=&s->first;
        while (*p) {
            Waiter *w=*p;
            if (w->need>s->count) { p=&w->next; continue; }
            s->count-=w->need; *p=w->next; w->done=1;
            if (profile_sync) w->granted=now_ns();
            notify_grant(w);
        }
    }
    pthread_mutex_unlock(&chain->guard);
    return result;
}
static int32_t wake_all(Sema *s,int32_t result) {
    int32_t count=0;
    while (s->first) {
        Waiter *w=s->first; s->first=w->next;
        w->result=result; w->done=1; ++count;
        notify_grant(w);
    }
    return count;
}
static ABI int32_t sem_cancel(uint32_t id,int32_t count,int32_t *waiters) {
    Chain *chain=acquire_chain(0,id);
    Sema *s=find(id);
    int32_t result=0;
    if (!s) result=ERR(3);
    else if (count>s->maximum) result=ERR(22);
    else {
        int32_t n=wake_all(s,ERR(85));
        if (waiters) *waiters=n;
        s->count=count<0 ? s->initial : count;
    }
    pthread_mutex_unlock(&chain->guard);
    return result;
}
static ABI int32_t sem_delete(uint32_t id) {
    Chain *chain=acquire_chain(0,id);
    Sema **p=&registry[id % HandleBuckets];
    while (*p && (*p)->id!=id) p=&(*p)->next;
    if (!*p) { pthread_mutex_unlock(&chain->guard); return ERR(3); }
    Sema *s=*p; *p=s->next; s->deleted=1; ++chain->deleted;
    wake_all(s,ERR(13));
    if (!s->active) free(s);
    pthread_mutex_unlock(&chain->guard);
    return 0;
}
/* A PS4 POSIX sem_t is an opaque handle stored in an eight-byte guest slot.
 * POSIX operations share the kernel semaphore queue, returning -1 with guest errno. */
static int32_t sem_errno(int32_t error) {
    if (!error) return 0;
    error&=0xff;
    *runtime_errno()=error==3 ? 22 : error;
    return -1;
}
static uint32_t posix_sem_id(const uint64_t *slot) {
    return slot && *slot<=UINT32_MAX ? (uint32_t)*slot : 0;
}
static ABI int32_t posix_sem_init(uint64_t *slot,int32_t pshared,uint32_t value) {
    (void)pshared; /* The PS4 ABI accepts this argument for unnamed semaphores. */
    if (!slot || value>INT32_MAX) return sem_errno(ERR(22));
    uint32_t id;
    int32_t result=sem_create(&id,"POSIX",1,(int32_t)value,INT32_MAX,NULL);
    if (!result) *slot=id;
    return sem_errno(result);
}
static ABI int32_t posix_sem_destroy(uint64_t *slot) {
    int32_t result=sem_delete(posix_sem_id(slot));
    if (!result) *slot=0;
    return sem_errno(result);
}
static ABI int32_t posix_sem_wait(const uint64_t *slot) {
    return sem_errno(sem_wait(posix_sem_id(slot),1,NULL));
}
static ABI int32_t posix_sem_timedwait(const uint64_t *slot,const int64_t *deadline) {
    if (!deadline || deadline[1]<0 || deadline[1]>=1000000000) return sem_errno(ERR(22));
    if (deadline[0]<0) {
        int32_t result=sem_poll(posix_sem_id(slot),1);
        return sem_errno(result==ERR(16) ? ERR(60) : result);
    }
    struct timespec end={.tv_sec=(time_t)deadline[0],.tv_nsec=(long)deadline[1]};
    return sem_errno(wait_count(posix_sem_id(slot),1,NULL,1,&end));
}
static ABI int32_t posix_sem_post(const uint64_t *slot) {
    int32_t result=sem_signal(posix_sem_id(slot),1);
    return sem_errno(result==ERR(22) ? ERR(84) : result);
}

typedef struct FlagWaiter {
    uint64_t mask,result;
    uint32_t mode;
    int priority,done;
    int32_t error;
    uint64_t granted;
    int personal, polling;
    unsigned notified;
    pthread_cond_t event;
    struct FlagWaiter *next;
} FlagWaiter;
static void notify_flag(FlagWaiter *w) {
    if (w->polling) __atomic_store_n(&w->notified,1,__ATOMIC_RELEASE);
    else host_check(pthread_cond_signal(&w->event));
}
typedef struct EventFlag {
    uint64_t id,bits;
    uint32_t attributes,active;
    int deleted;
    pthread_cond_t changed;
    unsigned selective;
    FlagWaiter *waiters;
    struct EventFlag *next;
} EventFlag;
static EventFlag *flags[HandleBuckets];
static uint64_t next_flag=1;

static EventFlag *find_flag(uint64_t id) {
    for (EventFlag *f=flags[id % HandleBuckets];f;f=f->next) if (f->id==id) return f;
    return NULL;
}
static void free_flag(EventFlag *f) {
    host_check(pthread_cond_destroy(&f->changed));
    free(f);
}
static ABI int32_t flag_create(uint64_t *out,const char *name,uint32_t attributes,
                               uint64_t bits,const void *options) {
    if (!out || !name || options || (attributes & ~0x33u) ||
        (attributes & 3)==3 || (attributes & 0x30)==0x30) return ERR(22);
    if (strlen(name)>=32) return ERR(63);
    EventFlag *f=calloc(1,sizeof(*f));
    if (!f) return ERR(12);
    pthread_condattr_t attr;
    host_check(pthread_condattr_init(&attr));
    host_check(pthread_condattr_setclock(&attr,WAIT_CLOCK));
    host_check(pthread_cond_init(&f->changed,&attr));
    host_check(pthread_condattr_destroy(&attr));
    f->bits=bits; f->attributes=attributes;
    pthread_mutex_lock(&id_guard);
    f->id=next_flag++;
    pthread_mutex_unlock(&id_guard);
    Chain *chain=acquire_chain(1,f->id);
    f->next=flags[f->id % HandleBuckets]; flags[f->id % HandleBuckets]=f; *out=f->id;
    pthread_mutex_unlock(&chain->guard);
    return 0;
}
static int flag_grant(EventFlag *f,FlagWaiter *w) {
    const uint64_t matching=f->bits & w->mask;
    const int ready=(w->mode & 3)==1 ? matching==w->mask : matching!=0;
    if (!ready) return 0;
    w->result=f->bits;
    if (w->mode & 0x10) f->bits=0;
    if (w->mode & 0x20) f->bits&=~w->mask;
    w->done=1;
    return 1;
}
static int32_t flag_wait_for(uint64_t id,uint64_t mask,uint32_t mode,uint64_t *result,
                             uint32_t *timeout,int poll) {
    if (!mask || (mode & ~0x33u) || !(mode & 3) ||
        (mode & 3)==3 || (mode & 0x30)==0x30) return ERR(22);
    uint64_t began=0,resumed=0;
    FlagWaiter w={.mask=mask,.mode=mode,.priority=runtime_thread_priority()};
    Chain *chain=acquire_chain(1,id);
    EventFlag *f=find_flag(id);
    if (!f) {
        pthread_mutex_unlock(&chain->guard);
        return ERR(3);
    }
    if (!(f->attributes & 0x20) && f->waiters) {
        pthread_mutex_unlock(&chain->guard);
        return ERR(1);
    }
    if (!flag_grant(f,&w)) {
        if (poll || (timeout && !*timeout)) {
            w.result=f->bits;
            w.error=poll ? ERR(16) : ERR(60);
        } else {
            // Repeated partial grants benefit from targeted wakeups. Keep
            // broadcasts for all-ready barriers. A waiter never switches
            // its condition while enrolled, including across mode changes.
            w.personal=split && f->selective;
            if (w.personal) {
                if (timeout) {
                    pthread_condattr_t attr;
                    host_check(pthread_condattr_init(&attr));
                    host_check(pthread_condattr_setclock(&attr,WAIT_CLOCK));
                    host_check(pthread_cond_init(&w.event,&attr));
                    host_check(pthread_condattr_destroy(&attr));
                } else host_check(pthread_cond_init(&w.event,NULL));
            }
            pthread_cond_t *event=w.personal ? &w.event : &f->changed;
            FlagWaiter **position=&f->waiters;
            while (*position && (!(f->attributes & 2) || (*position)->priority<=w.priority))
                position=&(*position)->next;
            w.next=*position; *position=&w; ++f->active;
            const uint64_t deadline=timeout ? now_ns()+(uint64_t)*timeout*1000 : 0;
            const struct timespec end={.tv_sec=(time_t)(deadline/1000000000),.tv_nsec=(long)(deadline%1000000000)};
            if (profile_sync) began=now_ns();
            if (w.personal && !timeout) {
                uint64_t start=now_ns();
                if (can_probe(start,Event)) probe(chain,&w.polling,&w.notified,start,Event);
            }
            while (!w.done && !f->deleted) {
                int status=timeout ? pthread_cond_timedwait(event,&chain->guard,&end)
                                   : pthread_cond_wait(event,&chain->guard);
                if (status==ETIMEDOUT && !w.done && !f->deleted) {
                    w.error=ERR(60); w.result=f->bits; *timeout=0;
                    break;
                }
                if (status!=ETIMEDOUT) host_check(status);
            }
            if (w.granted) resumed=now_ns();
            if (!w.done) {
                position=&f->waiters;
                while (*position!=&w) position=&(*position)->next;
                *position=w.next;
                if (f->deleted) w.error=ERR(13);
            }
            if (w.personal) host_check(pthread_cond_destroy(&w.event));
            if (!--f->active && f->deleted) free_flag(f);
        }
    }
    if (result) *result=w.result;
    pthread_mutex_unlock(&chain->guard);
    if (w.granted) sample_handoff(1,began,w.granted,resumed);
    return w.error;
}
static ABI int32_t flag_wait(uint64_t id,uint64_t mask,uint32_t mode,uint64_t *result,uint32_t *timeout) {
    return flag_wait_for(id,mask,mode,result,timeout,0);
}
static ABI int32_t flag_poll(uint64_t id,uint64_t mask,uint32_t mode,uint64_t *result) {
    return flag_wait_for(id,mask,mode,result,NULL,1);
}
static ABI int32_t flag_set(uint64_t id,uint64_t bits) {
    Chain *chain=acquire_chain(1,id);
    EventFlag *f=find_flag(id);
    const int32_t result=f ? 0 : ERR(3);
    if (f) {
        f->bits|=bits;
        FlagWaiter **next=&f->waiters;
        int wake=0,grants=0;
        while (*next) {
            FlagWaiter *w=*next;
            if (flag_grant(f,w)) {
                *next=w->next; ++grants;
                if (profile_sync) w->granted=now_ns();
                if (w->personal) notify_flag(w);
                else wake=1;
            }
            else next=&w->next;
        }
        if (split && grants) {
            if (f->waiters) f->selective=16;
            else if (f->selective) --f->selective;
        }
        if (wake) host_check(pthread_cond_broadcast(&f->changed));
    }
    pthread_mutex_unlock(&chain->guard);
    return result;
}
static ABI int32_t flag_clear(uint64_t id,uint64_t mask) {
    Chain *chain=acquire_chain(1,id);
    EventFlag *f=find_flag(id);
    const int32_t result=f ? 0 : ERR(3);
    if (f) f->bits&=mask;
    pthread_mutex_unlock(&chain->guard);
    return result;
}
static ABI int32_t flag_cancel(uint64_t id,uint64_t bits,int32_t *waiters) {
    Chain *chain=acquire_chain(1,id);
    EventFlag *f=find_flag(id);
    const int32_t result=f ? 0 : ERR(3);
    if (f) {
        f->bits=bits;
        int32_t count=0;
        while (f->waiters) {
            FlagWaiter *w=f->waiters;
            f->waiters=w->next;
            w->error=ERR(85); w->result=bits; w->done=1;
            if (w->personal) notify_flag(w);
            ++count;
        }
        if (waiters) *waiters=count;
        if (count) host_check(pthread_cond_broadcast(&f->changed));
    }
    pthread_mutex_unlock(&chain->guard);
    return result;
}
static ABI int32_t flag_delete(uint64_t id) {
    Chain *chain=acquire_chain(1,id);
    EventFlag **item=&flags[id % HandleBuckets];
    while (*item && (*item)->id!=id) item=&(*item)->next;
    EventFlag *f=*item;
    const int32_t result=f ? 0 : ERR(3);
    if (f) {
        *item=f->next;
        f->deleted=1;
        if (!f->active) free_flag(f);
        else {
            for (FlagWaiter *w=f->waiters;w;w=w->next)
                if (w->personal) notify_flag(w);
            host_check(pthread_cond_broadcast(&f->changed));
        }
    }
    pthread_mutex_unlock(&chain->guard);
    return result;
}
/* Read-only test/diagnostic snapshot, not exposed to guest code. */
unsigned runtime_sema_waiters(uint32_t id) {
    Chain *chain=acquire_chain(0,id);
    Sema *s=find(id); unsigned n=0;
    if (s) for (Waiter *w=s->first;w;w=w->next) ++n;
    pthread_mutex_unlock(&chain->guard);
    return n;
}
uintptr_t runtime_sema_resolve(const char *name) {
    if (!strcmp(name,"188x57JYp0g#p#J")) return (uintptr_t)sem_create;
    if (!strcmp(name,"Zxa0VhQVTsk#p#J")) return (uintptr_t)sem_wait;
    if (!strcmp(name,"4czppHBiriw#p#J")) return (uintptr_t)sem_signal;
    if (!strcmp(name,"12wOHk8ywb0#p#J")) return (uintptr_t)sem_poll;
    if (!strcmp(name,"4DM06U2BNEY#p#J")) return (uintptr_t)sem_cancel;
    if (!strcmp(name,"R1Jvn8bSCW8#p#J")) return (uintptr_t)sem_delete;
    if (!strcmp(name,"pDuPEf3m4fI#I#J")) return (uintptr_t)posix_sem_init;
    if (!strcmp(name,"cDW233RAwWo#I#J")) return (uintptr_t)posix_sem_destroy;
    if (!strcmp(name,"YCV5dGGBcCo#I#J")) return (uintptr_t)posix_sem_wait;
    if (!strcmp(name,"w5IHyvahg-o#I#J")) return (uintptr_t)posix_sem_timedwait;
    if (!strcmp(name,"IKP8typ0QUk#I#J")) return (uintptr_t)posix_sem_post;
    if (!strcmp(name,"BpFoboUJoZU#p#J")) return (uintptr_t)flag_create;
    if (!strcmp(name,"8mql9OcQnd4#p#J")) return (uintptr_t)flag_delete;
    if (!strcmp(name,"IOnSvHzqu6A#p#J")) return (uintptr_t)flag_set;
    if (!strcmp(name,"JTvBflhYazQ#p#J")) return (uintptr_t)flag_wait;
    if (!strcmp(name,"9lvj5DjHZiA#p#J")) return (uintptr_t)flag_poll;
    if (!strcmp(name,"7uhBFWRAS60#p#J")) return (uintptr_t)flag_clear;
    if (!strcmp(name,"PZku4ZrXJqg#p#J")) return (uintptr_t)flag_cancel;
    return 0;
}
void runtime_sema_report(void) {
    size_t created=0,deleted=0,acquired=0,signaled=0,timed_out=0;
    pthread_once(&locks_once,init_locks);
    for (unsigned i=0;i<(split ? HandleBuckets : 1);++i) {
        Chain *c=acquire_chain(0,i);
        created+=c->created; deleted+=c->deleted; acquired+=c->acquired;
        signaled+=c->signaled; timed_out+=c->timed_out;
        pthread_mutex_unlock(&c->guard);
    }
    printf("Runtime: semaphores created=%zu, deleted=%zu, acquired=%zu, signals=%zu, timeouts=%zu\n",
           created,deleted,acquired,signaled,timed_out);
}

/* Audited SysV calls with at most six integer/pointer arguments and no FP inputs. */
int runtime_sema_register_args(const void *fn) {
    return fn == (const void *)sem_wait ||
           fn == (const void *)sem_poll ||
           fn == (const void *)sem_signal ||
           fn == (const void *)sem_cancel ||
           fn == (const void *)posix_sem_wait ||
           fn == (const void *)posix_sem_timedwait ||
           fn == (const void *)posix_sem_post ||
           fn == (const void *)flag_wait ||
           fn == (const void *)flag_poll ||
           fn == (const void *)flag_set ||
           fn == (const void *)flag_clear ||
           fn == (const void *)flag_cancel;
}
