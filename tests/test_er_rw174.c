// Linux host: cc -pthread -std=gnu11 -Isrc tests/test_er_rw174.c
#include "../src/runtime_rwlock.c"
#include <assert.h>
#include <sched.h>
#include <stdatomic.h>
enum { N=12 };
static Rwlock *shared, *other[300];
static pthread_barrier_t phase;
static atomic_int entered;
static unsigned total;
static void *worker(void *arg) {
    uintptr_t id=(uintptr_t)arg;
    pthread_barrier_wait(&phase);
    // Race first use, overflow the four local holder slots and recurse.
    assert(!rw_read(&shared));
    assert(!rw_read(&shared));
    assert(rw_trywrite(&shared)==error(EBUSY));
    assert(rw_write(&shared)==error(EDEADLK));
    pthread_barrier_wait(&phase);
    pthread_barrier_wait(&phase);
    assert(!rw_unlock(&shared));
    assert(!rw_unlock(&shared));
    pthread_barrier_wait(&phase);
    for(unsigned i=0;i<2000;i++){
        Rwlock **slot=&other[(id*19+i)%300];
        assert(!rw_read(slot));assert(!rw_unlock(slot));
        assert(!rw_write(&shared));++total;assert(!rw_unlock(&shared));
    }
    return NULL;
}
static void *pending(void *unused){
    (void)unused;
    GuestTime bad={0,1000000000};
    GuestTime past={0,1};
    assert(rw_tryread(&shared)==error(EBUSY));
    assert(rw_timedwrite(&shared,&bad)==error(EINVAL));
    assert(rw_timedread(&shared,&past)==error(ETIMEDOUT));
    atomic_store(&entered,1);
    assert(!rw_read(&shared));
    assert(!rw_unlock(&shared));
    return NULL;
}
int main(void){
    assert(!pthread_barrier_init(&phase,NULL,N+1));
    pthread_t t[N];
    for(uintptr_t i=0;i<N;i++)assert(!pthread_create(t+i,NULL,worker,(void*)i));
    pthread_barrier_wait(&phase);pthread_barrier_wait(&phase);
    assert(rw_destroy(&shared)==error(EBUSY));
    assert(rw_unlock(&shared)==error(EPERM));
    pthread_barrier_wait(&phase);pthread_barrier_wait(&phase);
    for(unsigned i=0;i<N;i++)assert(!pthread_join(t[i],NULL));
    assert(total==N*2000);
    assert(!pthread_barrier_destroy(&phase));
    for(unsigned i=0;i<300;i++)assert(!rw_destroy(other+i));
    assert(!rw_timedwrite(&shared,NULL));
    assert(!pthread_create(t,NULL,pending,NULL));
    while(!atomic_load(&entered))sched_yield();
    assert(rw_destroy(&shared)==error(EBUSY));
    Rwlock *alias=shared;
    assert(!rw_unlock(&alias));assert(!pthread_join(t[0],NULL));
    assert(!rw_destroy(&shared));
    assert(rw_read(&shared)==error(EINVAL));
    assert(rw_unlock(&alias)==error(EINVAL));
    assert(!rw_init(&shared,NULL,NULL));
    assert(!posix_rw_write(&shared));
    assert(posix_rw_read(&shared)==11);
    assert(!posix_rw_unlock(&shared));
    assert(!rw_destroy(&shared));
    puts("PASS static initialization, recursive reads, timeouts, alias, ownership, 24000 writes");
}
