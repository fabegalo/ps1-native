#pragma once
// Independent control for tests only: one instruction at a time, written from psx-spx, sharing no code with the translator.
// It is never linked into the console or the session.
#include "machine.h"
struct Control{
  Machine m;u32 pc=0xBFC00000,npc=0xBFC00004;bool slot=false,brk=false;u32 cur=0;bool faulted=false;
  void trap(u32 code,u32 bad=0,bool addr=false){if(addr)m.badVaddr=bad;u32 v=m.raiseException(code,slot?cur-4:cur,slot);pc=v;npc=v+4;faulted=true;}
  void step(){
    cur=pc;u32 w=m.readBus(cur,4);m.retired++;faulted=false;
    u32 R[32];memcpy(R,m.r,sizeof R);            // operands before the pending load lands
    u32 preg=m.loadReg,pval=m.loadValue;u32 nreg=0,nval=0,wreg=0,wval=0;
    u32 op=w>>26,s=(w>>21)&31,t=(w>>16)&31,d=(w>>11)&31,sh=(w>>6)&31,f=w&63,iu=w&0xffff,is=(u32)(s32)(s16)iu;
    u32 target=npc+4;bool branch=false;u32 ea=R[s]+is;
    auto W=[&](u32 reg,u32 v){wreg=reg;wval=v;};
    auto L=[&](u32 reg,u32 v){nreg=reg;nval=v;};
    auto B=[&](bool c){branch=true;if(c)target=cur+4+(is<<2);};
    #define TRAP(...) {trap(__VA_ARGS__);slot=false;return;}
    switch(op){
    case 0:switch(f){
      case 0:W(d,R[t]<<sh);break;case 2:W(d,R[t]>>sh);break;case 3:W(d,(u32)((s32)R[t]>>sh));break;
      case 4:W(d,R[t]<<(R[s]&31));break;case 6:W(d,R[t]>>(R[s]&31));break;case 7:W(d,(u32)((s32)R[t]>>(R[s]&31)));break;
      case 8:branch=true;target=R[s];break;case 9:branch=true;target=R[s];W(d,cur+8);break;
      case 12:TRAP(8);case 13:TRAP(9);
      case 16:W(d,m.hi);break;case 17:m.hi=R[s];break;case 18:W(d,m.lo);break;case 19:m.lo=R[s];break;
      case 24:{s64 x=(s64)(s32)R[s]*(s32)R[t];m.lo=(u32)x;m.hi=(u32)(x>>32);break;}
      case 25:{u64 x=(u64)R[s]*R[t];m.lo=(u32)x;m.hi=(u32)(x>>32);break;}
      case 26:if(!R[t]){m.hi=R[s];m.lo=(s32)R[s]<0?1:~0u;}else if(R[s]==0x80000000u&&R[t]==~0u){m.hi=0;m.lo=R[s];}
              else{m.lo=(u32)((s32)R[s]/(s32)R[t]);m.hi=(u32)((s32)R[s]%(s32)R[t]);}break;
      case 27:if(!R[t]){m.hi=R[s];m.lo=~0u;}else{m.lo=R[s]/R[t];m.hi=R[s]%R[t];}break;
      case 32:{s64 x=(s64)(s32)R[s]+(s32)R[t];if(x!=(s32)x)TRAP(12);W(d,(u32)x);break;}
      case 33:W(d,R[s]+R[t]);break;
      case 34:{s64 x=(s64)(s32)R[s]-(s32)R[t];if(x!=(s32)x)TRAP(12);W(d,(u32)x);break;}
      case 35:W(d,R[s]-R[t]);break;case 36:W(d,R[s]&R[t]);break;case 37:W(d,R[s]|R[t]);break;case 38:W(d,R[s]^R[t]);break;
      case 39:W(d,~(R[s]|R[t]));break;case 42:W(d,(s32)R[s]<(s32)R[t]);break;case 43:W(d,R[s]<R[t]);break;
      default:TRAP(10);}break;
    case 1:{bool c=(t&1)?(s32)R[s]>=0:(s32)R[s]<0;if((t&0x1e)==0x10)W(31,cur+8);B(c);break;}
    case 3:W(31,cur+8);[[fallthrough]];
    case 2:branch=true;target=((cur+4)&0xf0000000)|((w&0x3ffffff)<<2);break;
    case 4:B(R[s]==R[t]);break;case 5:B(R[s]!=R[t]);break;case 6:B((s32)R[s]<=0);break;case 7:B((s32)R[s]>0);break;
    case 8:{s64 x=(s64)(s32)R[s]+(s32)is;if(x!=(s32)x)TRAP(12);W(t,(u32)x);break;}
    case 9:W(t,ea);break;case 10:W(t,(s32)R[s]<(s32)is);break;case 11:W(t,R[s]<is);break;
    case 12:W(t,R[s]&iu);break;case 13:W(t,R[s]|iu);break;case 14:W(t,R[s]^iu);break;case 15:W(t,iu<<16);break;
    case 16:if(s==0)L(t,m.host->readCop0(m,d));else if(s==4)m.host->writeCop0(m,d,R[t]);else if(s==16&&f==16)m.sr=(m.sr&~15u)|((m.sr>>2)&15);else TRAP(10);break;
    case 18:if(s&16)m.gte.run(w&0x1ffffff);else if(s==0)L(t,m.gte.readData(d));else if(s==2)L(t,m.gte.readControl(d));else if(s==4)m.gte.writeData(d,R[t]);else if(s==6)m.gte.writeControl(d,R[t]);else TRAP(10);break;
    case 32:{u8 v=(u8)m.readBus(ea,1);L(t,(u32)(s32)(s8)v);break;}case 36:{u8 v=(u8)m.readBus(ea,1);L(t,v);break;}
    case 33:{if(ea&1)TRAP(4,ea,true);u16 v=(u16)m.readBus(ea,2);L(t,(u32)(s32)(s16)v);break;}
    case 37:{if(ea&1)TRAP(4,ea,true);u16 v=(u16)m.readBus(ea,2);L(t,v);break;}
    case 35:{if(ea&3)TRAP(4,ea,true);u32 v=(u32)m.readBus(ea,4);L(t,v);break;}
    case 34:case 38:{u32 k=ea&3,o=preg==t&&t?pval:R[t],v=m.readBus(ea&~3u,4);
      if(op==34){static const u32 K[]={0xffffff,0xffff,0xff,0};L(t,(o&K[k])|(v<<(24-8*k)));}
      else{static const u32 K[]={0,0xff000000,0xffff0000,0xffffff00};L(t,(o&K[k])|(v>>(8*k)));}break;}
    case 40:m.writeBus(ea,(u8)R[t],1);break;case 41:if(ea&1)TRAP(5,ea,true);m.writeBus(ea,(u16)R[t],2);break;
    case 43:if(ea&3)TRAP(5,ea,true);m.writeBus(ea,R[t],4);break;
    case 42:case 46:{u32 k=ea&3,v=m.readBus(ea&~3u,4);
      if(op==42){static const u32 K[]={0xffffff00,0xffff0000,0xff000000,0};v=(v&K[k])|(R[t]>>(24-8*k));}
      else{static const u32 K[]={0,0xff,0xffff,0xffffff};v=(v&K[k])|(R[t]<<(8*k));}m.writeBus(ea&~3u,v,4);break;}
    case 50:{if(ea&3)TRAP(4,ea,true);u32 v=(u32)m.readBus(ea,4);m.gte.writeData(t,v);break;}
    case 58:if(ea&3)TRAP(5,ea,true);m.writeBus(ea,m.gte.readData(t),4);break;
    default:TRAP(10);}
    #undef TRAP
    if(preg&&preg!=wreg&&preg!=nreg)m.r[preg]=pval;
    if(wreg)m.r[wreg]=wval;
    m.loadReg=nreg;m.loadValue=nval;
    slot=branch;pc=npc;npc=branch?target:npc+4;
  }
};
