#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define DEV "/dev/sbpipe0"
#define OK(x) do { if (!(x)) {fprintf(stderr,"FAIL line %d: %s errno=%d\n",__LINE__,#x,errno);exit(1);} } while(0)
static double now(void){
 struct timespec t;
 clock_gettime(CLOCK_MONOTONIC,&t);
 return t.tv_sec+t.tv_nsec/1e9;
}
static int events(int fd){
 struct pollfd p={fd,POLLIN|POLLOUT,0};
 OK(poll(&p,1,0)>=0);
 return p.revents;
}
static void reap(pid_t pid){
 int s;
 OK(waitpid(pid,&s,0)==pid && WIFEXITED(s) && WEXITSTATUS(s)==0);
}
static void blocked(pid_t pid){
 usleep(150000);
 OK(waitpid(pid,NULL,WNOHANG)==0);
}
static void wake_test(void){
 int fd=open(DEV,O_RDWR);
 char c;
 OK(fd>=0);
 pid_t pid=fork();
 OK(pid>=0);
 if(!pid){OK(read(fd,&c,1)==1 && c=='x');_exit(0);}
 blocked(pid);
 double t=now();
 OK(write(fd,"x",1)==1);
 reap(pid);
 double dt=now()-t;
 printf("T04 wake latency %.3f s\n",dt);
 if(dt>=1.0){puts("FAIL T04 latency >= 1s");exit(42);}
 puts("PASS T04");
 close(fd);
}
static void handler(int sig){(void)sig;}
static void basic(void){
 char a[256],b[256];
 for(int i=0;i<256;i++) a[i]=(char)i;
 int f=open(DEV,O_RDWR|O_NONBLOCK),g=open("/dev/sbpipe1",O_RDWR|O_NONBLOCK);
 OK(f>=0 && g>=0);
 OK(lseek(f,0,SEEK_SET)==-1 && errno==ESPIPE);
 OK(read(f,b,1)==-1 && errno==EAGAIN);
 OK(write(g,"G",1)==1 && read(f,b,1)==-1 && errno==EAGAIN);
 OK(read(g,b,1)==1 && b[0]=='G');close(g);
 puts("PASS T01");
 OK((events(f)&(POLLIN|POLLOUT))==POLLOUT);
 OK(write(f,a,100)==100 && read(f,b,90)==90 && !memcmp(a,b,90));
 OK((events(f)&(POLLIN|POLLOUT))==(POLLIN|POLLOUT));
 OK(write(f,a+100,150)==118);
 OK((events(f)&(POLLIN|POLLOUT))==POLLIN);
 OK(write(f,a,1)==-1 && errno==EAGAIN);
 OK(read(f,b,200)==128 && !memcmp(b,a+90,128));
 puts("PASS T02");
 OK(write(f,a,65)==65 && write(f,a,64)==-1 && errno==EAGAIN);
 OK(read(f,b,128)==65 && !memcmp(a,b,65));
 long page=sysconf(_SC_PAGESIZE);
 char *p=mmap(NULL,2*page,PROT_READ|PROT_WRITE,MAP_ANONYMOUS|MAP_PRIVATE,-1,0);
 OK(p!=MAP_FAILED && !mprotect(p+page,page,PROT_NONE));
 OK(write(f,a,32)==32);
 OK(write(f,p+page-8,32)==-1 && errno==EFAULT);
 OK(read(f,p+page-8,32)==-1 && errno==EFAULT);
 OK(read(f,b,128)==32 && !memcmp(a,b,32));
 munmap(p,2*page);close(f);
 puts("PASS T03");
 wake_test();
 f=open(DEV,O_RDWR);
 OK(f>=0 && write(f,a,128)==128);
 pid_t pid=fork();OK(pid>=0);
 if(!pid){OK(write(f,a,64)==64);_exit(0);}
 blocked(pid);OK(read(f,b,63)==63);blocked(pid);
 OK(read(f,b,1)==1);reap(pid);
 OK(read(f,b,128)==128 && !memcmp(b,a+64,64) && !memcmp(b+64,a,64));
 puts("PASS T05");
 struct sigaction sa={.sa_handler=handler};
 sigemptyset(&sa.sa_mask);OK(!sigaction(SIGALRM,&sa,NULL));
 ualarm(150000,0);OK(read(f,b,1)==-1 && errno==EINTR);
 OK(write(f,a,128)==128);
 ualarm(150000,0);OK(write(f,a,1)==-1 && errno==EINTR);
 OK(read(f,b,128)==128 && !memcmp(a,b,128));
 puts("PASS T06");
 int r=open(DEV,O_RDONLY);OK(r>=0);
 pid=fork();OK(pid>=0);
 if(!pid){close(f);OK(read(r,b,1)==0);_exit(0);}
 blocked(pid);close(f);reap(pid);
 OK(read(r,b,1)==0 && (events(r)&POLLHUP));
 int w=open(DEV,O_WRONLY);OK(w>=0 && write(w,a,3)==3);close(w);
 OK(read(r,b,9)==3 && !memcmp(a,b,3) && read(r,b,1)==0);
 puts("PASS T07");
 w=open(DEV,O_WRONLY);OK(w>=0);
 pid=fork();OK(pid>=0);
 if(!pid){usleep(150000);OK(write(w,"p",1)==1);_exit(0);}
 struct pollfd q={r,POLLIN,0};
 OK(poll(&q,1,2000)==1 && (q.revents&POLLIN));
 OK(read(r,b,1)==1 && b[0]=='p');reap(pid);close(w);close(r);
 puts("PASS T08");
}
#define LIMIT (1u<<27)
static unsigned char seen[4][LIMIT/8];
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static unsigned sent[4],received[4],duplicates,mixed;
static atomic_int stop;
static pthread_barrier_t gate;
static int writers[4],readers[4];
struct record {uint32_t id,seq,payload[14];};
_Static_assert(sizeof(struct record)==64,"size");
static struct record make_record(unsigned id,unsigned seq){
 struct record x={id,seq,{0}};
 for(unsigned j=0;j<14;j++) x.payload[j]=(seq*2654435761u)^(id*1234567u)^j;
 return x;
}
static void *produce(void *arg){
 long i=(long)arg;
 pthread_barrier_wait(&gate);
 while(!atomic_load(&stop)){
  OK(sent[i]<LIMIT);
  struct record x=make_record(i,sent[i]);
  OK(write(writers[i],&x,64)==64);
  sent[i]++;
 }
 close(writers[i]);return NULL;
}
static void *consume(void *arg){
 long i=(long)arg;
 pthread_barrier_wait(&gate);
 for(;;){
  struct record x;
  ssize_t n=read(readers[i],&x,64);
  if(!n)break;
  OK(n==64);
  struct record y=make_record(x.id,x.seq);
  pthread_mutex_lock(&lock);
  if(x.id>=4 || x.seq>=LIMIT || memcmp(&x,&y,64)) mixed++;
  else{
   unsigned char *s=&seen[x.id][x.seq/8],bit=1u<<(x.seq%8);
   if(*s&bit)duplicates++;
   else{*s|=bit;received[x.id]++;}
  }
  pthread_mutex_unlock(&lock);
 }
 close(readers[i]);return NULL;
}
static void stress(void){
 pthread_t t[8];
 OK(!pthread_barrier_init(&gate,NULL,9));
 for(long i=0;i<4;i++){
  writers[i]=open(DEV,O_WRONLY);readers[i]=open(DEV,O_RDONLY);
  OK(writers[i]>=0 && readers[i]>=0);
  OK(!pthread_create(&t[i],NULL,produce,(void*)i));
  OK(!pthread_create(&t[i+4],NULL,consume,(void*)i));
 }
 pthread_barrier_wait(&gate);
 double start=now();
 do{sleep(1);}while(now()-start<60);
 atomic_store(&stop,1);
 double duration=now()-start;
 for(int i=0;i<8;i++)OK(!pthread_join(t[i],NULL));
 unsigned missing=0,extra=0;
 for(int i=0;i<4;i++){
  unsigned lost=0;
  for(unsigned j=0;j<sent[i];j++)if(!(seen[i][j/8]&(1u<<(j%8))))lost++;
  missing+=lost;extra+=received[i]-(sent[i]-lost);
  printf("writer=%d sent=%u unique=%u missing=%u\n",i,sent[i],received[i],lost);
  OK(sent[i]>0);
 }
 printf("4W+4R seconds=%.3f missing=%u duplicate=%u mixed=%u extra=%u\n",duration,missing,duplicates,mixed,extra);
 OK(!missing && !duplicates && !mixed && !extra);
 puts("PASS T09");
}
int main(int argc,char **argv){
 setbuf(stdout,NULL);
 OK(argc==2);
 if(!strcmp(argv[1],"basic"))basic();
 else if(!strcmp(argv[1],"stress"))stress();
 else if(!strcmp(argv[1],"wake"))wake_test();
 else return 2;
 return 0;
}
