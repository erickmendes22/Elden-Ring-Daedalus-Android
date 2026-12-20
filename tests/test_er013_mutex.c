// Compile with -Isrc -ffunction-sections -Wl,--gc-sections -pthread
#include "runtime_mutex.c"
#include <assert.h>
static GuestMutex *m;
static unsigned count;
static void *worker(void *arg) {
    (void)arg;
    for(unsigned i=0;i<50000;i++) {
        assert(!mutex_lock(&m));
        ++count;
        assert(!mutex_unlock(&m));
    }
    return NULL;
}
int main(void) {
    assert(!runtime_mutex_unary(mutex_destroy));
    assert(!runtime_mutex_unary(mutex_init));
    assert(!runtime_mutex_unary(NULL));
    assert(!mutex_init(&m,NULL,NULL));
    for(unsigned i=0;i<2;i++) {
        int32_t (ABI *ops[])(GuestMutex**)={i?posix_mutex_lock:mutex_lock,
            i?posix_mutex_trylock:mutex_trylock,i?posix_mutex_unlock:mutex_unlock};
        for(unsigned j=0;j<3;j++) {
            assert(runtime_mutex_unary(ops[j]));
            assert((uint32_t)ops[j](NULL)==(i?22u:0x80020016u));
        }
        assert(!ops[0](&m));
        assert((uint32_t)ops[1](&m)==(i?16u:0x80020010u));
        assert(!ops[2](&m));
    }
    pthread_t threads[4];
    for(int i=0;i<4;i++)assert(!pthread_create(&threads[i],NULL,worker,NULL));
    for(int i=0;i<4;i++)assert(!pthread_join(threads[i],NULL));
    assert(count==200000);
    assert(!mutex_destroy(&m));
    puts("PASS mutex");
}
