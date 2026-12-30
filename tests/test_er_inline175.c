#include "../src/runtime_mutex.c"
#include "../src/er_mutex_inline.h"
#include <assert.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <asm/prctl.h>
#include <unistd.h>
static _Thread_local uintptr_t tcb[3];
static void *identity(void){return tcb;}
static void attach175(void){
    tcb[2]=(uintptr_t)tcb;
    assert(!syscall(SYS_arch_prctl,ARCH_SET_GS,tcb));
}
typedef int32_t (*Op)(GuestMutex **);
static Op make_op(Op fallback){
    uint8_t *p=mmap(NULL,4096,PROT_READ|PROT_WRITE,MAP_ANONYMOUS|MAP_PRIVATE,-1,0);
    assert(p!=MAP_FAILED);
    er_mutex_code(p,runtime_mutex_inline_op((const void *)fallback));
    // Redirect the slow entry to C in the native x86 test.
    p[3]=0x48; p[4]=0xb8; memcpy(p+5,&fallback,8); p[13]=0xff;p[14]=0xe0;
    assert(!mprotect(p,4096,PROT_READ|PROT_EXEC));
    return (Op)p;
}
#ifndef HARNESS
static Op take,drop,probe;
static GuestMutex *shared;
static unsigned count;
static void *worker(void *unused){
    (void)unused;attach175();
    for(int i=0;i<50000;i++){
        assert(!take(&shared));
        count++;
        assert(!drop(&shared));
    }
    return NULL;
}
static void *contender(void *arg) {
    (void)arg; attach175();
    assert(probe(&shared)==orbis_error(EBUSY));
    assert(drop(&shared)==orbis_error(EPERM));
    assert(mutex_timedlock(&shared,1000)==timed_error(ETIMEDOUT));
    return NULL;
}
static GuestCond *event;
static int done;
static void *signal_waiter(void *arg) {
    (void)arg; attach175();
    assert(!take(&shared));
    done=1;
    assert(!cond_signal(&event));
    assert(!drop(&shared));
    return NULL;
}
int main(void){
    runtime_mutex_inline_init(identity);attach175();
    take=make_op(mutex_lock);drop=make_op(mutex_unlock);probe=make_op(mutex_trylock);
    assert(take(NULL)==orbis_error(EINVAL));
    assert(!mutex_init(&shared,NULL,NULL));
    assert(!take(&shared)&&shared->owner==(uintptr_t)identity());
    assert(!drop(&shared)&&!shared->owner);
    assert(!probe(&shared)&&!drop(&shared));
    pthread_t th[6];assert(!take(&shared));
    for(int i=0;i<6;i++)assert(!pthread_create(th+i,NULL,worker,NULL));
    while(!(__atomic_load_n(&shared->owner,__ATOMIC_ACQUIRE)&1))sched_yield();
    assert(!drop(&shared));
    for(int i=0;i<6;i++)assert(!pthread_join(th[i],NULL));
    assert(count==300000&&shared->owner==1);
    assert(!mutex_destroy(&shared));assert(take(&shared)==orbis_error(EINVAL));
    GuestAttr a={2},*ap=&a;
    assert(!mutex_init(&shared,&ap,NULL));
    assert(!take(&shared)&&!take(&shared)&&!drop(&shared)&&!drop(&shared));
    assert(!mutex_destroy(&shared));
    shared=NULL;
    assert(!take(&shared)&&shared->owner==(uintptr_t)identity());
    assert(!pthread_create(th,NULL,contender,NULL));
    assert(!pthread_join(th[0],NULL));
    assert(!drop(&shared)&&!mutex_destroy(&shared));
    assert(!mutex_init(&shared,NULL,NULL)&&!take(&shared));
    assert(take(&shared)==orbis_error(EDEADLK));
    assert(!drop(&shared)&&!mutex_destroy(&shared));
    assert(!mutex_init(&shared,NULL,NULL)&&!take(&shared));
    assert(!cond_init(&event,NULL,NULL));
    assert(!pthread_create(th,NULL,signal_waiter,NULL));
    while(!done)assert(!cond_wait(&event,&shared));
    assert(!drop(&shared)&&!pthread_join(th[0],NULL));
    assert(!cond_destroy(&event)&&!mutex_destroy(&shared));
    GuestCond *cond=NULL;
    assert(!mutex_init(&shared,NULL,NULL)&&!take(&shared));
    struct timespec d={1,0};
    assert(cond_wait_until(&cond,&shared,&d)==timed_error(ETIMEDOUT));
    assert(!drop(&shared)&&!cond_destroy(&cond)&&!mutex_destroy(&shared));
}
#endif
