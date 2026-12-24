// SPDX-License-Identifier: BSD-2-Clause
// rbcli: a client of runningboardd written on Apple's RunningBoardServices: every call of RBSServiceLocalProtocol that needs no extension; run by diff.sh
// against Apple's daemon and against ours (rbxl.dylib turns the client's connection to another service name).
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <objc/message.h>
#include <xpc/xpc.h>
#include <dlfcn.h>
#include <spawn.h>
#include <signal.h>
static FILE *wire;
#define C(x) NSClassFromString(@#x)
#define M(t) ((t(*)(id,SEL,...))objc_msgSend)
static id S(id o,const char*s){return M(id)(o,sel_registerName(s));}
static id S1(id o,const char*s,id a){return M(id)(o,sel_registerName(s),a);}
static NSString *norm(id o){ NSString*d=[o description]?:@"(nil)"; return d; }
#define T(nm, expr) do{ fprintf(wire,"CALL %s\n",nm); printf("== %s\n",nm); fflush(stdout); NSError*e=nil; @try{ id r=(expr); printf("  r=%s\n",norm(r).UTF8String);}@catch(NSException*x){printf("  EXC %s\n",x.name.UTF8String);} if(e)printf("  err=%s %ld %s\n",e.domain.UTF8String,(long)e.code,[e.userInfo description].UTF8String); fflush(stdout);}while(0)
#define EP (id*)&e
int main(int argc,char**argv){@autoreleasepool{ setbuf(stdout,0);
 wire=fopen(getenv("RBS_WIRE")?:"/dev/null","a"); setlinebuf(wire);
 dlopen("/System/Library/PrivateFrameworks/RunningBoardServices.framework/RunningBoardServices",2);
 pid_t kid; char*av[]={"/bin/sleep","120",0}; extern char**environ; posix_spawn(&kid,"/bin/sleep",0,0,av,environ);
 id cn=S(C(RBSConnection),"sharedInstance");
 id me=S(C(RBSProcessHandle),"currentProcess"); T("currentProcess",me); 
 id myid=S(me,"identity"), inst=S(me,"instance");
 id kident=M(id)(C(RBSProcessIdentifier),sel_registerName("identifierWithPid:"),(int)kid);
 id pred=S1(C(RBSProcessPredicate),"predicateMatchingIdentifier:",kident);
 T("handleForPredicate",M(id)(cn,sel_registerName("handleForPredicate:error:"),pred,EP));
 id kh=M(id)(cn,sel_registerName("handleForPredicate:error:"),pred,(void*)0); id kinst=S(kh,"instance"), kid_=S(kh,"identity");

 T("processName",S1(cn,"processName:",@((int)kid)));
 T("statesForPredicate",M(id)(cn,sel_registerName("statesForPredicate:withDescriptor:error:"),pred,S(C(RBSProcessStateDescriptor),"descriptor"),EP));
 id desc=S(C(RBSProcessStateDescriptor),"descriptor"); M(void)(desc,sel_registerName("setValues:"),(long)0x3f);
 T("statesForPredicateAll",M(id)(cn,sel_registerName("statesForPredicate:withDescriptor:error:"),pred,desc,EP));
 T("limitations",M(id)(cn,sel_registerName("limitationsForInstance:error:"),kinst,EP));
 T("lastExit",M(id)(cn,sel_registerName("lastExitContextForInstance:error:"),kinst,EP));
 T("hostProcess",M(id)(cn,sel_registerName("hostProcessForInstance:error:"),kinst,EP));
 T("infoPlist",M(id)(cn,sel_registerName("infoPlistResultForInstance:forKeys:error:"),kinst,[NSSet setWithObject:@"CFBundleName"],EP));
 T("isAngel",@(M(BOOL)(cn,sel_registerName("isIdentityAnAngel:withError:"),kid_,EP)));
 T("preventLaunch",M(id)(cn,sel_registerName("preventLaunchPredicatesWithError:"),EP));
 T("busyExt",M(id)(cn,sel_registerName("busyExtensionInstancesFromSet:error:"),[NSSet setWithObject:kinst],EP));
 T("captureIds",M(id)(cn,sel_registerName("identifiersForStateCaptureSubsystems:"),EP));
 T("capture",M(id)(cn,sel_registerName("captureStateForSubsystem:error:"),@"x",EP));
 T("descsByPid",M(id)(cn,sel_registerName("assertionDescriptorsByPidWithFlattenedAttributes:error:"),(BOOL)1,EP));
 T("handleForKey",S1(cn,"handleForKey:",kinst));
 T("portForIdentifier",S1(cn,"portForIdentifier:",kident));
 id attr=M(id)(C(RBSDomainAttribute),sel_registerName("attributeWithDomain:name:"),@"com.apple.webkit",@"Foreground");
 id tgt=M(id)(C(RBSTarget),sel_registerName("targetWithPid:"),(int)kid);
 id as=M(id)([C(RBSAssertion) alloc],sel_registerName("initWithExplanation:target:attributes:"),@"rbcli",tgt,@[attr]);
 T("acquire",@(M(BOOL)(as,sel_registerName("acquireWithError:"),EP)));
 T("descsByPid2",M(id)(cn,sel_registerName("assertionDescriptorsByPidWithFlattenedAttributes:error:"),(BOOL)1,EP));
 T("statesAfter",M(id)(cn,sel_registerName("statesForPredicate:withDescriptor:error:"),pred,desc,EP));
 T("invalidate",@(M(BOOL)(as,sel_registerName("invalidateWithError:"),EP)));
 T("invalidateAgain",@(M(BOOL)(cn,sel_registerName("invalidateAssertion:error:"),as,EP)));
 T("invalidateId",@(M(BOOL)(cn,sel_registerName("invalidateAssertionWithIdentifier:error:"),S(as,"identifier"),EP)));
 /* predicates: how many processes each matches (those that depend on the machine are printed as yes / no) */
 if(kh){ id P=C(RBSProcessPredicate); NSArray*ps=@[
   S1(P,"predicateMatchingIdentifiers:",[NSSet setWithObject:kident]), S1(P,"predicateMatchingExecPathStartsWith:",@"/bin/sleep"),
   M(id)(P,sel_registerName("predicateMatchingEuid:"),(int)getuid()), S1(P,"predicateNotMatchingPredicate:",pred),
   S1(P,"predicateMatchingAnyPredicate:",@[pred]), S1(P,"predicateMatchingPredicates:",@[pred]), S1(P,"predicateMatchingIdentity:",kid_), S1(P,"predicateMatchingHandle:",kh)];
  int i=0; for(id p in ps){ NSError*e=nil; NSArray*r=M(id)(cn,sel_registerName("statesForPredicate:withDescriptor:error:"),p,S(C(RBSProcessStateDescriptor),"descriptor"),EP);
   printf("== predicate %d\n  r=%s err=%s\n",i++,r.count==0?"none":r.count==1?"one":"many",e?"yes":"no"); } }
 /* a target that ends while an assertion is held on it */
 { pid_t k2; posix_spawn(&k2,"/bin/sleep",0,0,av,environ);
   id at=M(id)(C(RBSDomainAttribute),sel_registerName("attributeWithDomain:name:"),@"com.apple.webkit",@"Foreground");
   id a=M(id)([C(RBSAssertion) alloc],sel_registerName("initWithExplanation:target:attributes:"),@"dies",M(id)(C(RBSTarget),sel_registerName("targetWithPid:"),(int)k2),@[at]);
   dispatch_semaphore_t d=dispatch_semaphore_create(0);
   S1(a,"setInvalidationHandler:",^(id x,id err){ printf("  invalidated err=%s\n",err?"yes":"no"); fflush(stdout); dispatch_semaphore_signal(d); });
   T("acquireThenDie",@(M(BOOL)(a,sel_registerName("acquireWithError:"),EP))); sleep(1); kill(k2,9);
   dispatch_semaphore_wait(d,dispatch_time(0,4e9)); T("validAfterDeath",@(M(BOOL)(a,sel_registerName("isValid")))); }
 dispatch_semaphore_t sem=dispatch_semaphore_create(0), sem2=dispatch_semaphore_create(0);
 fprintf(wire,"CALL monitor\n"); printf("== monitor\n");
 id mon=S1(C(RBSProcessMonitor),"monitorWithConfiguration:",^(id cfg){ S1(cfg,"setPredicates:",@[pred]); S1(cfg,"setStateDescriptor:",desc); S1(cfg,"setUpdateHandler:",^(id m,id h,id u){printf("  monitor update state=%s\n",norm(S(u,"state")).UTF8String); dispatch_semaphore_signal(sem);}); });
 dispatch_semaphore_wait(sem,dispatch_time(0,3e9));
 fprintf(wire,"CALL death\n"); printf("== death\n");
 M(void)(cn,sel_registerName("subscribeToProcessDeath:handler:"),kident,^(id a,id b){printf("  died %s / %s\n",norm(a).UTF8String,norm(b).UTF8String); dispatch_semaphore_signal(sem2);});
 sleep(1);
 id ctx=S1(C(RBSTerminateContext),"defaultContextWithExplanation:",@"rbcli kill");
 id treq=M(id)([C(RBSTerminateRequest) alloc],sel_registerName("initWithPredicate:context:"),pred,ctx);
 T("terminate",@(M(BOOL)(cn,sel_registerName("executeTerminateRequest:assertion:error:"),treq,(void*)0,EP)));
 dispatch_semaphore_wait(sem2,dispatch_time(0,4e9)); sleep(1);
 T("lastExitDead",M(id)(cn,sel_registerName("lastExitContextForInstance:error:"),kinst,EP));
 T("handleDead",M(id)(cn,sel_registerName("handleForPredicate:error:"),pred,EP));
 T("monitorInvalidate",(S(mon,"invalidate"),@"ok"));
 id st=M(id)(C(RBSProcessExitStatus),sel_registerName("statusWithDomain:code:"),(long)1,(long)0);
 T("terminateDead",@(M(BOOL)(cn,sel_registerName("executeTerminateRequest:assertion:error:"),treq,(void*)0,EP)));
 id as2=M(id)([C(RBSAssertion) alloc],sel_registerName("initWithExplanation:target:attributes:"),@"x",tgt,@[attr]);
 T("acquireDead",@(M(BOOL)(as2,sel_registerName("acquireWithError:"),EP)));
 T("intendToExit",(M(void)(cn,sel_registerName("intendToExit:withStatus:"),inst,st),@"ok"));
 sleep(1); kill(kid,9); fclose(wire);
}}
