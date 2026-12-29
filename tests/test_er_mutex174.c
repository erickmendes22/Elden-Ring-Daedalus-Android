#include "../src/runtime_mutex.c"
#include <assert.h>
int main(void) {
    GuestMutex *m[512]={0};
    for(unsigned i=0;i<512;i++){
        assert(!mutex_lock(&m[i]));
        assert((uintptr_t)m[i]%64==0);
        assert(mutex_trylock(&m[i])==orbis_error(EBUSY));
        assert(mutex_lock(&m[i])==orbis_error(EDEADLK));
    }
    for(unsigned i=0;i<512;i++){
        assert(!mutex_unlock(&m[i]));
        assert(!mutex_destroy(&m[i]));
        assert(mutex_lock(&m[i])==orbis_error(EINVAL));
    }
    GuestAttr recursive={2}, *attr=&recursive;
    GuestMutex *r=NULL;
    assert(!mutex_init(&r,&attr,NULL));
    assert(!mutex_lock(&r));
    assert(!mutex_lock(&r));
    assert(!mutex_unlock(&r));
    assert(!mutex_unlock(&r));
    assert(!mutex_destroy(&r));
}
