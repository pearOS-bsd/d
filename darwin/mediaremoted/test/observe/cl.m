#import <Foundation/Foundation.h>
#import <dlfcn.h>
typedef void (^B)(CFDictionaryRef);
int main(int c,char**v){@autoreleasepool{
 void*h=dlopen("/System/Library/PrivateFrameworks/MediaRemote.framework/MediaRemote",RTLD_NOW);
 if(!h){puts(dlerror());return 1;}
 void(*gi)(dispatch_queue_t,B)=dlsym(h,"MRMediaRemoteGetNowPlayingInfo");
 void(*gp)(dispatch_queue_t,void(^)(BOOL))=dlsym(h,"MRMediaRemoteGetNowPlayingApplicationIsPlaying");
 BOOL(*sc)(int,id)=dlsym(h,"MRMediaRemoteSendCommand");
 void(*reg)(dispatch_queue_t)=dlsym(h,"MRMediaRemoteRegisterForNowPlayingNotifications");
 if(reg)reg(dispatch_get_main_queue());
 gi(dispatch_get_main_queue(),^(CFDictionaryRef d){NSLog(@"info %@",d);});
 gp(dispatch_get_main_queue(),^(BOOL p){NSLog(@"playing %d",p);});
 if(c>1&&sc)sc(atoi(v[1]),nil);
 [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:6]];
}return 0;}
