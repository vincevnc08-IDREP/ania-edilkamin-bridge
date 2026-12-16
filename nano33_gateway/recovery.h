#pragma once
#include <InternalStorage.h>
#include <ChaChaPoly.h>
#include "update_key.h"
constexpr uint32_t versionAnia=27;
uint32_t lastRequest=0,lastKick=0;
void kick(){
 if(millis()-lastKick>=500 && !WDT->STATUS.bit.SYNCBUSY){
  WDT->CLEAR.reg=WDT_CLEAR_CLEAR_KEY;lastKick=millis();
 }
}
void watchdogStart(){
 GCLK->GENDIV.reg=GCLK_GENDIV_ID(2)|GCLK_GENDIV_DIV(5);
 while(GCLK->STATUS.bit.SYNCBUSY){}
 GCLK->GENCTRL.reg=GCLK_GENCTRL_ID(2)|GCLK_GENCTRL_SRC_OSCULP32K|GCLK_GENCTRL_DIVSEL|GCLK_GENCTRL_GENEN;
 while(GCLK->STATUS.bit.SYNCBUSY){}
 GCLK->CLKCTRL.reg=GCLK_CLKCTRL_ID_WDT|GCLK_CLKCTRL_GEN_GCLK2|GCLK_CLKCTRL_CLKEN;
 while(GCLK->STATUS.bit.SYNCBUSY){}
 WDT->CONFIG.reg=WDT_CONFIG_PER_16K;
 WDT->CTRL.reg=WDT_CTRL_ENABLE;
 while(WDT->STATUS.bit.SYNCBUSY){}
}
bool exactRead(uint8_t *dst,size_t n,uint32_t start){
 uint32_t at=millis();
 while(n){
  if(millis()-at>3000||millis()-start>60000)return false;
  kick();
  int r=client.read(dst,n);
  if(r>0){dst+=r;n-=r;at=millis();}
  else delay(2);
 }
 return true;
}
bool receiveUpdate(){
 uint8_t header[24],tag[16],buf[256],plain[256];
 uint32_t start=millis(),size,rev;
 if(!exactRead(header,24,start)||memcmp(header,"AN33",4))return false;
 memcpy(&rev,header+4,4);memcpy(&size,header+8,4);
 if(rev<=versionAnia||size<8192||size%256||size+256>InternalStorage.maxSize())return false;
 ChaChaPoly cipher;
 if(!cipher.setKey(updateKey,32)||!cipher.setIV(header+12,12))return false;
 cipher.addAuthData(header,24);
 if(!exactRead(tag,16,start)||!cipher.checkTag(tag,16))return false;
 header[23]^=1;
 if(!cipher.setKey(updateKey,32)||!cipher.setIV(header+12,12))return false;
 cipher.addAuthData(header,24);
 if(!InternalStorage.open(size))return false;
 bool ok=true;
 for(uint32_t pos=0;pos<size;pos+=256){
  if(!exactRead(buf,256,start)){ok=false;break;}
  cipher.decrypt(plain,buf,256);
  if(!pos){
   uint32_t sp,pc;memcpy(&sp,plain,4);memcpy(&pc,plain+4,4);
   if(sp<0x20000000||sp>0x20008000||!(pc&1)||pc<8193||pc>=8192+size){ok=false;break;}
  }
  for(auto b:plain)InternalStorage.write(b);
 }
 InternalStorage.close();
 if(!ok||!exactRead(tag,16,start)||!cipher.checkTag(tag,16))return false;
 client.println("VERIFIED");delay(100);client.stop();
 WDT->CTRL.reg=0;while(WDT->STATUS.bit.SYNCBUSY){}
 InternalStorage.apply();return true;
}
