/* Linux rwlocks behind PS4 pointer-to-handle ABI. The registry protects
   lifetime, static initialization and ownership; waiting happens outside it. */
#define _GNU_SOURCE
#include "runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <errno.h>
#include <limits.h>
typedef struct Holder {
    pthread_t thread;
    unsigned readers, writer, pending;
    struct Holder *next;
} Holder;
typedef struct Rwlock {
    pthread_rwlock_t native;
    Holder *holders;
    Holder local[4]; // first readers/writer need no heap allocation
    unsigned used;
    unsigned inflight;
    struct Rwlock *next;
} Rwlock;
typedef struct { int64_t seconds, nanoseconds; } GuestTime;
typedef struct {
    _Alignas(64) pthread_mutex_t guard;
    Rwlock *first;
    size_t created, reads, writes, unlocks;
} Registry;
enum { Chains=128 };
static Registry table[Chains];
static pthread_once_t once=PTHREAD_ONCE_INIT;
static pthread_mutex_t init_guard=PTHREAD_MUTEX_INITIALIZER;
static void init_table(void) {
    for (unsigned i=0;i<Chains;i++)
        if (pthread_mutex_init(&table[i].guard,NULL)) abort();
}
static Registry *chain_for(Rwlock *r) {
    uintptr_t key=(uintptr_t)r >> 4;
    return &table[(key ^ (key>>7)) & (Chains-1)];
}
static int32_t error(int e) {
    if (!e) return 0;
    unsigned code;
    switch(e) {
    case EPERM: code=1; break;
    case EDEADLK: code=11; break;
    case ENOMEM: code=12; break;
    case EBUSY: code=16; break;
    case EINVAL: code=22; break;
    case EAGAIN: code=35; break;
    case ETIMEDOUT: code=60; break;
    default: fprintf(stderr,"STOP: unmapped rwlock error %d\n",e); exit(21);
    }
    return (int32_t)(UINT32_C(0x80020000)|code);
}
/* The bucket is chosen by object identity, including for copied handles. */
static Rwlock *find_locked(Registry *bucket,Rwlock *handle) {
    for (Rwlock *r=bucket->first; r; r=r->next) if (r==handle) return r;
    return NULL;
}
static int create_locked(Rwlock **out) {
    Rwlock *r=calloc(1,sizeof(*r));
    if (!r) return ENOMEM;
    int e=pthread_rwlock_init(&r->native,NULL);
    if (e) { free(r); return e; }
    Registry *bucket=chain_for(r);
    pthread_mutex_lock(&bucket->guard);
    r->next=bucket->first;
    bucket->first=r;
    ++bucket->created;
    __atomic_store_n(out,r,__ATOMIC_RELEASE);
    pthread_mutex_unlock(&bucket->guard);
    return 0;
}
static ABI int32_t rw_init(Rwlock **out, void *const *attr, const char *name) {
    (void)name;
    if (!out || (attr && !*attr)) return error(EINVAL);
    if (attr) { fputs("STOP: non-default PS4 rwlock attributes are not implemented\n",stderr); exit(21); }
    pthread_once(&once,init_table);
    /* POSIX allows uninitialized storage, so never read *out during init. */
    return error(create_locked(out));
}
static void prune_locked(Rwlock *r, Holder *h) {
    if (h->readers || h->writer || h->pending) return;
    Holder **link=&r->holders;
    while (*link!=h) link=&(*link)->next;
    *link=h->next;
    for (unsigned i=0;i<4;i++) {
        if (h==&r->local[i]) {
            r->used &= ~(1u<<i);
            return;
        }
    }
    free(h);
}
enum Operation { READ, WRITE, TRY_READ, TRY_WRITE, TIMED_READ, TIMED_WRITE };
static int32_t acquire(Rwlock **handle, enum Operation op, const GuestTime *time) {
    if (!handle) return error(EINVAL);
    int writer=op==WRITE || op==TRY_WRITE || op==TIMED_WRITE;
    int attempt=op==TRY_READ || op==TRY_WRITE;
    int timed=op==TIMED_READ || op==TIMED_WRITE;
    pthread_once(&once,init_table);
    int e=0;
    Rwlock *key=__atomic_load_n(handle,__ATOMIC_ACQUIRE);
    if (!key) {
        pthread_mutex_lock(&init_guard);
        if (!__atomic_load_n(handle,__ATOMIC_ACQUIRE)) e=create_locked(handle);
        key=__atomic_load_n(handle,__ATOMIC_ACQUIRE);
        pthread_mutex_unlock(&init_guard);
        if (e) return error(e);
    }
    Registry *bucket=chain_for(key);
    pthread_mutex_lock(&bucket->guard);
    Rwlock *r=__atomic_load_n(handle,__ATOMIC_ACQUIRE)==key ? find_locked(bucket,key) : NULL;
    if (!r) { pthread_mutex_unlock(&bucket->guard); return error(e ? e : EINVAL); }
    Holder *h=r->holders;
    while (h && !pthread_equal(h->thread,pthread_self())) h=h->next;
    if (h && (h->writer || (writer && h->readers))) {
        pthread_mutex_unlock(&bucket->guard); return error(attempt ? EBUSY : EDEADLK);
    }
    if (h && h->readers==UINT_MAX) { pthread_mutex_unlock(&bucket->guard); return error(EAGAIN); }
    if (!h) {
        if (r->used!=15) {
            const unsigned i=__builtin_ctz(~r->used);
            r->used |= 1u<<i;
            h=&r->local[i];
            *h=(Holder){0};
        } else h=calloc(1,sizeof(*h));
        if (!h) { pthread_mutex_unlock(&bucket->guard); return error(ENOMEM); }
        h->thread=pthread_self(); h->next=r->holders; r->holders=h;
    }
    // With no competing owner or pending native call, finish the try
    // while the bucket is held. Never sleep under the registry lock.
    // Do not let a new reader jump ahead of an existing native waiter.
    if (!r->inflight && !h->next && h==r->holders && !h->readers) {
        int quick=writer ? pthread_rwlock_trywrlock(&r->native)
                         : pthread_rwlock_tryrdlock(&r->native);
        if (!quick) {
            if (writer) { h->writer=1; ++bucket->writes; }
            else { h->readers=1; ++bucket->reads; }
            pthread_mutex_unlock(&bucket->guard);
            return 0;
        }
    }
    ++r->inflight; ++h->pending;
    pthread_mutex_unlock(&bucket->guard);
    /* Timed operations first try the lock, matching POSIX timeout validation. */
    if (attempt || timed) e=writer ? pthread_rwlock_trywrlock(&r->native) : pthread_rwlock_tryrdlock(&r->native);
    else e=writer ? pthread_rwlock_wrlock(&r->native) : pthread_rwlock_rdlock(&r->native);
    if (timed && e==EBUSY) {
        if (!time || time->nanoseconds<0 || time->nanoseconds>=1000000000) e=EINVAL;
        else {
            struct timespec deadline={.tv_sec=(time_t)time->seconds,.tv_nsec=(long)time->nanoseconds};
            e=writer ? pthread_rwlock_timedwrlock(&r->native,&deadline) : pthread_rwlock_timedrdlock(&r->native,&deadline);
        }
    }
    pthread_mutex_lock(&bucket->guard);
    --r->inflight; --h->pending;
    if (!e) {
        if (writer) { h->writer=1; ++bucket->writes; }
        else { ++h->readers; ++bucket->reads; }
    }
    prune_locked(r,h);
    pthread_mutex_unlock(&bucket->guard); return error(e);
}
static ABI int32_t rw_read(Rwlock **r) { return acquire(r,READ,NULL); }
static ABI int32_t rw_write(Rwlock **r) { return acquire(r,WRITE,NULL); }
static ABI int32_t rw_tryread(Rwlock **r) { return acquire(r,TRY_READ,NULL); }
static ABI int32_t rw_trywrite(Rwlock **r) { return acquire(r,TRY_WRITE,NULL); }
static ABI int32_t rw_timedread(Rwlock **r,const GuestTime *t) { return acquire(r,TIMED_READ,t); }
static ABI int32_t rw_timedwrite(Rwlock **r,const GuestTime *t) { return acquire(r,TIMED_WRITE,t); }
static ABI int32_t rw_unlock(Rwlock **handle) {
    if (!handle) return error(EINVAL);
    pthread_once(&once,init_table);
    Rwlock *key=__atomic_load_n(handle,__ATOMIC_ACQUIRE);
    Registry *bucket=chain_for(key);
    pthread_mutex_lock(&bucket->guard);
    Rwlock *r=__atomic_load_n(handle,__ATOMIC_ACQUIRE)==key ? find_locked(bucket,key) : NULL;
    if (!r) { pthread_mutex_unlock(&bucket->guard); return error(EINVAL); }
    Holder *h=r->holders;
    while (h && !pthread_equal(h->thread,pthread_self())) h=h->next;
    if (!h || (!h->readers && !h->writer)) { pthread_mutex_unlock(&bucket->guard); return error(EPERM); }
    int e=pthread_rwlock_unlock(&r->native);
    if (!e) { if (h->writer) h->writer=0; else --h->readers; ++bucket->unlocks; }
    prune_locked(r,h);
    pthread_mutex_unlock(&bucket->guard); return error(e);
}
static ABI int32_t rw_destroy(Rwlock **handle) {
    if (!handle) return error(EINVAL);
    if (!__atomic_load_n(handle,__ATOMIC_ACQUIRE)) return 0;
    pthread_once(&once,init_table);
    Rwlock *key=__atomic_load_n(handle,__ATOMIC_ACQUIRE);
    Registry *bucket=chain_for(key);
    pthread_mutex_lock(&bucket->guard);
    Rwlock *r=__atomic_load_n(handle,__ATOMIC_ACQUIRE)==key ? find_locked(bucket,key) : NULL;
    if (!r) { pthread_mutex_unlock(&bucket->guard); return error(EINVAL); }
    if (r->inflight || r->holders) { pthread_mutex_unlock(&bucket->guard); return error(EBUSY); }
    int e=pthread_rwlock_destroy(&r->native);
    if (!e) {
        Rwlock **link=&bucket->first;
        while (*link!=r) link=&(*link)->next;
        *link=r->next; __atomic_store_n(handle,(Rwlock *)(uintptr_t)1,__ATOMIC_RELEASE); free(r);
    }
    pthread_mutex_unlock(&bucket->guard); return error(e);
}
/* The POSIX exports return an errno directly, unlike the scePthread variants. */
static ABI int32_t posix_rw_read(Rwlock **handle) { return (uint32_t)rw_read(handle) & 0xffff; }
static ABI int32_t posix_rw_write(Rwlock **handle) { return (uint32_t)rw_write(handle) & 0xffff; }
static ABI int32_t posix_rw_unlock(Rwlock **handle) { return (uint32_t)rw_unlock(handle) & 0xffff; }

uintptr_t runtime_rwlock_resolve(const char *name) {
    if (!strcmp(name,"6ULAa0fq4jA#p#J")) return (uintptr_t)rw_init;
    if (!strcmp(name,"BB+kb08Tl9A#p#J")) return (uintptr_t)rw_destroy;
    if (!strcmp(name,"Ox9i0c7L5w0#p#J")) return (uintptr_t)rw_read;
    if (!strcmp(name,"mqdNorrB+gI#p#J")) return (uintptr_t)rw_write;
    if (!strcmp(name,"XD3mDeybCnk#p#J")) return (uintptr_t)rw_tryread;
    if (!strcmp(name,"bIHoZCTomsI#p#J")) return (uintptr_t)rw_trywrite;
    if (!strcmp(name,"+L98PIbGttk#p#J")) return (uintptr_t)rw_unlock;
    if (!strcmp(name,"iPtZRWICjrM#p#J")) return (uintptr_t)rw_timedread;
    if (!strcmp(name,"adh--6nIqTk#p#J")) return (uintptr_t)rw_timedwrite;
    if (!strcmp(name,"iGjsr1WAtI0#p#J") || !strcmp(name,"iGjsr1WAtI0#I#J")) return (uintptr_t)posix_rw_read;
    if (!strcmp(name,"sIlRvQqsN2Y#p#J") || !strcmp(name,"sIlRvQqsN2Y#I#J")) return (uintptr_t)posix_rw_write;
    if (!strcmp(name,"EgmLo6EWgso#p#J") || !strcmp(name,"EgmLo6EWgso#I#J")) return (uintptr_t)posix_rw_unlock;
    return 0;
}
void runtime_rwlock_report(void) {
    size_t created=0,reads=0,writes=0,unlocks=0;
    pthread_once(&once,init_table);
    for (unsigned i=0;i<Chains;i++) {
        Registry *b=&table[i];
        pthread_mutex_lock(&b->guard);
        created+=b->created; reads+=b->reads;
        writes+=b->writes; unlocks+=b->unlocks;
        pthread_mutex_unlock(&b->guard);
    }
    printf("Runtime: rwlocks created=%zu, reads=%zu, writes=%zu, unlocks=%zu\n",
           created,reads,writes,unlocks);
}

// All exports take at most three integer or pointer arguments.
int runtime_rwlock_register_args(const void *fn) {
    return fn == (const void *)rw_init ||
           fn == (const void *)rw_destroy ||
           fn == (const void *)rw_read ||
           fn == (const void *)rw_write ||
           fn == (const void *)rw_tryread ||
           fn == (const void *)rw_trywrite ||
           fn == (const void *)rw_unlock ||
           fn == (const void *)rw_timedread ||
           fn == (const void *)rw_timedwrite ||
           fn == (const void *)posix_rw_read ||
           fn == (const void *)posix_rw_write ||
           fn == (const void *)posix_rw_unlock;
}
