#include <AudioToolbox/AudioToolbox.h>
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <notify.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <math.h>
#define P "com.h15.probe.v2."
#define EGT3 0x65677433u
static int reg(const char *s){int t=-1;return notify_register_check(s,&t)==0?t:-1;}
static uint64_t get(int t){uint64_t v=0;if(t>=0)notify_get_state(t,&v);return v;}
static void set(int t,uint64_t v){if(t>=0)notify_set_state(t,v);}
#ifdef PROBE
static OSStatus (*orig)(AudioUnit,AudioUnitRenderActionFlags *,const AudioTimeStamp *,UInt32,AudioBufferList *);
static _Atomic uint64_t request,frames,seen,eligible;
static _Atomic uint32_t rate_seen;
static _Atomic int busy;
static uint64_t last;
static uint32_t pos,phase;
static float wave[1024];
static int ready;
static OSStatus process(AudioUnit u,AudioUnitRenderActionFlags *flags,const AudioTimeStamp *ts,UInt32 n,AudioBufferList *b){
 OSStatus err=orig(u,flags,ts,n,b);uint64_t r=atomic_load(&request);
 if(err||!r||!u||!b||atomic_exchange(&busy,1))return err;
 if(r!=atomic_load(&request))goto end;
 AudioComponent c=AudioComponentInstanceGetComponent(u);AudioComponentDescription d={0};
 if(!c||AudioComponentGetDescription(c,&d)||d.componentSubType!=EGT3)goto end;
 atomic_fetch_add(&seen,1);
 AudioStreamBasicDescription f={0};UInt32 size=sizeof f;
 if(AudioUnitGetProperty(u,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Output,0,&f,&size)||size!=sizeof f)goto end;
 if(f.mFormatID!=kAudioFormatLinearPCM||f.mSampleRate<8000||f.mSampleRate>48000||f.mChannelsPerFrame!=1||f.mBitsPerChannel!=32||f.mBytesPerFrame!=4||!(f.mFormatFlags&kAudioFormatFlagIsFloat)||!(f.mFormatFlags&kAudioFormatFlagIsPacked)||(f.mFormatFlags&kAudioFormatFlagIsBigEndian)||b->mNumberBuffers!=1||b->mBuffers[0].mNumberChannels!=1||!b->mBuffers[0].mData||n>4096||b->mBuffers[0].mDataByteSize/4<n)goto end;
 atomic_fetch_add(&eligible,1);uint32_t rate=(uint32_t)f.mSampleRate;atomic_store(&rate_seen,rate);
 if((r&1)==0)goto end;
 if(last!=r){last=r;pos=phase=0;atomic_store(&frames,0);}
 uint32_t period=rate*3/5,on=rate*2/5;
 float *p=b->mBuffers[0].mData;uint32_t i=0;
 for(;i<n&&pos<period*6;i++,pos++){
  uint32_t off=pos%period;
  if(off<on){uint32_t inc=(uint32_t)(((pos/period)%2?1200.0:700.0)*4294967296.0/rate);float gain=1;uint32_t edge=rate/100;if(off<edge)gain=(float)off/edge;else if(on-off<edge)gain=(float)(on-off)/edge;p[i]=0.18f*gain*wave[phase>>22];phase+=inc;}
  else{p[i]=0;phase=0;}
 }
 if(i&&flags)*flags&=~kAudioUnitRenderAction_OutputIsSilence;
 atomic_fetch_add(&frames,i);
 end:atomic_store(&busy,0);return err;
}
static void *worker(void *unused){(void)unused;int cmd=reg(P "cmd"),live=reg(P "live"),s=reg(P "seen"),e=reg(P "eligible"),f=reg(P "frames"),rate=reg(P "rate");uint64_t prev=0;
 for(;;){uint64_t now=(uint64_t)time(NULL),r=get(cmd);if((r>>1)<=now||(r>>1)>now+10)r=0;if(r!=prev){atomic_store(&request,0);if(!atomic_exchange(&busy,1)){atomic_store(&seen,0);atomic_store(&eligible,0);atomic_store(&frames,0);atomic_store(&rate_seen,0);atomic_store(&request,r);prev=r;atomic_store(&busy,0);}}
 set(live,(now<<1)|(ready!=0));set(s,atomic_load(&seen));set(e,atomic_load(&eligible));set(f,atomic_load(&frames));set(rate,atomic_load(&rate_seen));usleep(100000);}
 return NULL;
}
__attribute__((constructor)) static void start(void){if(strcmp(getprogname(),"mediaserverd"))return;
 void *a=dlopen("/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox",RTLD_NOW);
 void (*hook)(void*,void*,void**)=dlsym(RTLD_DEFAULT,"MSHookFunction");
 if(!hook){void *s=dlopen("/var/jb/usr/lib/libsubstrate.dylib",RTLD_NOW);if(s)hook=dlsym(s,"MSHookFunction");}
 for(int i=0;i<1024;i++)wave[i]=sinf((float)i*6.28318530718f/1024);
 if(a&&hook){void *p=dlsym(a,"AudioUnitProcess");if(p){hook(p,(void*)process,(void**)&orig);ready=orig!=NULL;}}
 pthread_t t;if(!pthread_create(&t,NULL,worker,NULL))pthread_detach(t);
}
#else
static uint64_t readv(const char *s){int t=reg(s);uint64_t v=get(t);if(t>=0)notify_cancel(t);return v;}
static void report(void){printf("egt3 callbacks=%llu compatible=%llu generated frames=%llu sample rate=%llu\n",(unsigned long long)readv(P "seen"),(unsigned long long)readv(P "eligible"),(unsigned long long)readv(P "frames"),(unsigned long long)readv(P "rate"));}
int main(int argc,char **argv){if(argc<2){puts("h15probe status | discover --in-call | tone --in-call | stop");return 2;}int cmd=reg(P "cmd");if(cmd<0)return 1;if(!strcmp(argv[1],"stop")){set(cmd,0);return 0;}
 uint64_t now=time(NULL),live=readv(P "live");if(!(live&1)||now-(live>>1)>3){puts("Hook not loaded. Do not run tone.");return 1;}
 if(!strcmp(argv[1],"status")){report();return 0;}
 if(argc!=3||strcmp(argv[2],"--in-call"))return 2;
 int tone=!strcmp(argv[1],"tone");if(!tone&&strcmp(argv[1],"discover"))return 2;
 if(tone&&!readv(P "eligible")){puts("No compatible candidate; run discovery first.");return 1;}
 if(notify_set_state(cmd,((now+7)<<1)|tone))return 1;
 puts(tone?"Listen at remote end; short synthetic tone only.":"Discovery only; no samples changed.");fflush(stdout);
 for(int i=0;i<55;i++)usleep(100000);report();set(cmd,0);return 0;}
#endif
