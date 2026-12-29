/* Linux host: cc -std=gnu11 -pthread -Isrc tests/test_er_sync172.c -o sync172
 * Run with BB_ER_SYNC171=0 and 1. Exercise mixed timed/untimed waiters. */
#include "../src/runtime_sema.c"
#include <assert.h>
#include <sched.h>
typedef struct {uint64_t id,mask;int32_t rc;} Task;
static void *run(void *x){
 Task*t=x;uint32_t timeout=2000000;
 t->rc=flag_wait(t->id,t->mask,0x21,NULL,(t->mask==4 ? NULL : &timeout));
 return NULL;
}
static void enrolled(uint64_t id,unsigned n){
 uint64_t start=now_ns();
 for(;;){
  Chain*c=acquire_chain(1,id);
  EventFlag*f=find_flag(id);assert(f);
  unsigned count=0;for(FlagWaiter*w=f->waiters;w;w=w->next)count++;
  pthread_mutex_unlock(&c->guard);
  if(count==n)return;
  assert(now_ns()-start<1000000000ull);
  sched_yield();
 }
}
static void test_flags(void){
 uint32_t ids[513];
 for(int i=0;i<513;i++)assert(!sem_create(ids+i,"POSIX",1,0,1,NULL));
 for(int i=0;i<513;i++)assert(!sem_signal(ids[i],1));
 for(int i=512;i>=0;i--){assert(!sem_poll(ids[i],1));assert(!sem_delete(ids[i]));}
 for(int round=0;round<300;round++){
  uint64_t id;assert(!flag_create(&id,"mixed",0x21,0,NULL));
  pthread_t t[4];Task a[4];
  for(int i=0;i<4;i++){
   if(i==2){enrolled(id,2);assert(!flag_set(id,1));pthread_join(t[0],NULL);assert(!a[0].rc);}
   a[i]=(Task){id,1ull<<i,999};
   assert(!pthread_create(t+i,NULL,run,a+i));
  }
  enrolled(id,3);
  if(round%3==0)assert(!flag_set(id,14));
  if(round%3==1){int32_t n;assert(!flag_cancel(id,0,&n)&&n==3);}
  if(round%3==2)assert(!flag_delete(id));
  for(int i=1;i<4;i++){
   pthread_join(t[i],NULL);assert(a[i].rc==(round%3==0?0:round%3==1?ERR(85):ERR(13)));
  }
  if(round%3!=2)assert(!flag_delete(id));
 }
 puts("PASS mixed signals/cancel/delete x300 and 513 colliding handles");
}

static void *wait_one(void *ptr){
 uint32_t id=*(uint32_t*)ptr;
 return (void*)(uintptr_t)(uint32_t)sem_wait(id,1,NULL);
}
int main(void){
 test_flags();
 for(int i=0;i<600;i++){
  uint32_t id;pthread_t t[4];
  assert(!sem_create(&id,"POSIX",1,0,4,NULL));
  for(int j=0;j<4;j++)assert(!pthread_create(t+j,NULL,wait_one,&id));
  while(runtime_sema_waiters(id)<4)sched_yield();
  int32_t n;
  switch(i%3){
   case 0:assert(!sem_signal(id,4));break;
   case 1:assert(!sem_cancel(id,0,&n)&&n==4);break;
   case 2:break;
  }
  assert(!sem_delete(id));
  for(int j=0;j<4;j++){
   void *rc;pthread_join(t[j],&rc);
   assert((uintptr_t)rc==(uint32_t)(i%3==0?0:i%3==1?ERR(85):ERR(13)));
  }
 }
 puts("PASS 2400 untimed waits under grant/cancel/delete");
}

int runtime_thread_priority(void) { return 700; }
int32_t *runtime_errno(void) { static __thread int32_t e; return &e; }
