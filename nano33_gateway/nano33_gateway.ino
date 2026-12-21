/* SPDX-License-Identifier: GPL-3.0-or-later
 * Nano 33 IoT: WiFiNINA TCP bridge, external UART link, no RF replay.
 * NINA uses internal SPI1; BoardLink uses D11 TX / D12 RX.
 */
#include <SPI.h>
#include "wiring_private.h"
Uart BoardLink(&sercom1,12,11,SERCOM_RX_PAD_3,UART_TX_PAD_0);
void SERCOM1_Handler(){BoardLink.IrqHandler();}
#include <WiFiNINA.h>
#include "link_protocol.h"
#include "secrets.h"
const int CS_PIN=10, READY_PIN=2;
WiFiServer server(18765);
WiFiClient client;
uint32_t bootId=0, ackOutput=0, accepted=0, flags=LINK_BUSY;
uint32_t pendingId=0, pendingSince=0, lastGood=0, lastWifiTry=0, connectedSince=0;
uint32_t lastFlush=0, lastWifiCheck=0, spiGood=0, spiBad=0, spiHandshakeErrors=0;
int wifiStatus=WL_IDLE_STATUS;
char pendingCommand[41], line[112];size_t lineLen=0;
uint8_t netOut[1440];size_t netUsed=0;
uint8_t lastBadFrame[64], lastValidFrame[64];
uint32_t badHeader=0,badCrc=0;
bool authenticated=false, linkSynced=false, serverStarted=false;

void disconnectClient() {
 if(client)client.stop();authenticated=false;lineLen=0;pendingId=0;netUsed=0;
}
bool tokenMatches(const char *s) {
 const char *t=ANIA_LINK_TOKEN;size_t n=strlen(t);if(strlen(s)!=n)return false;
 uint8_t d=0;for(size_t i=0;i<n;i++)d|=(uint8_t)(s[i]^t[i]);return d==0;
}
void flushNetwork() {
 if(!netUsed)return;
 if(!authenticated||!client.connected()){netUsed=0;return;}
 size_t sent=client.write(netOut,netUsed);
 if(sent!=netUsed){disconnectClient();return;}
 netUsed=0;lastFlush=millis();
}
void spiTick() {
 static uint32_t lastTransaction=0;
 if((uint32_t)(micros()-lastTransaction)<1000)return;
 lastTransaction=micros();
 uint8_t tx[64]={0},rx[64];size_t count=0;
 lput(tx+4,bootId);lput(tx+12,ackOutput);
 if(pendingId){tx[3]=strlen(pendingCommand);lput(tx+8,pendingId);memcpy(tx+20,pendingCommand,tx[3]);}
 lseal(tx);BoardLink.write(tx,64);BoardLink.flush();
 uint32_t started=millis();bool valid=false;
 while((uint32_t)(millis()-started)<50){
  if(!BoardLink.available())continue;
  rx[count++]=(uint8_t)BoardLink.read();
  if(count<64)continue;
  if(lvalid(rx)){valid=true;break;}
  spiBad++;memcpy(lastBadFrame,rx,64);badCrc++;
  memmove(rx,rx+1,63);count=63;
 }
 if(!valid){spiHandshakeErrors++;return;}
 memcpy(lastValidFrame,rx,64);
 spiGood++;
 lastGood=millis();uint32_t b=lget(rx+4);
 if(b!=bootId){disconnectClient();bootId=b;linkSynced=false;ackOutput=lget(rx+8);}
 accepted=lget(rx+12);flags=lget(rx+16);
 if(flags&LINK_FAULT){disconnectClient();linkSynced=false;return;}
 uint32_t seq=lget(rx+8);
 if(rx[3]&&seq!=ackOutput){
  if(authenticated&&seq!=ackOutput+1){disconnectClient();}
  if(authenticated){
   if(netUsed+rx[3]>sizeof(netOut))flushNetwork();
   if(authenticated){memcpy(netOut+netUsed,rx+20,rx[3]);netUsed+=rx[3];}
  }
  ackOutput=seq;
 }
 if(pendingId&&accepted==pendingId)pendingId=0;
 if(!(flags&LINK_BUSY))linkSynced=true;
}
#include "recovery.h"
void setup() {
 watchdogStart();
 pinMode(CS_PIN,OUTPUT);digitalWrite(CS_PIN,HIGH);pinMode(READY_PIN,INPUT_PULLDOWN);
 pinMode(13,INPUT);
 BoardLink.begin(230400);pinPeripheral(11,PIO_SERCOM);pinPeripheral(12,PIO_SERCOM);
 Serial.begin(115200);WiFi.setTimeout(3000);
 // No wait for USB. Boot is passive: no command to the stove.
 lastWifiTry=millis()-15000u;
}
void loop() {
 kick();
 // Recover even if the server never reached us after a previous reset.
 // Leave active radio transactions alone. Limit resets during long outages.
 static uint32_t lastRecovery=0;
 uint32_t now=millis();
 if(now-lastRequest>=120000u && now-lastRecovery>=120000u &&
    !pendingId && (!linkSynced || !(flags&LINK_BUSY))){
  lastRecovery=now;
  disconnectClient();serverStarted=false;
  WiFi.end();delay(300);wifiStatus=WL_IDLE_STATUS;lastWifiTry=millis()-15000u;
  if(now-lastRequest>=600000u)NVIC_SystemReset();
 }
 if(Serial.available() && Serial.read()=='?') {
  Serial.print("ANIA_IOT version=28 link_revision=22 transport=UART baud=230400 wifi_status=");Serial.print(wifiStatus);
  Serial.print(" ip=");Serial.print(WiFi.localIP());
  Serial.print(" ready_pin=");Serial.print(digitalRead(READY_PIN));
  Serial.print(" uart_good=");Serial.print(spiGood);Serial.print(" uart_bad=");Serial.print(spiBad);
  Serial.print(" uart_timeouts=");Serial.print(spiHandshakeErrors);
  Serial.print(" bad_header=");Serial.print(badHeader);Serial.print(" bad_crc=");Serial.print(badCrc);
  Serial.print(" boot_id=");Serial.print(bootId);Serial.print(" flags=");Serial.print(flags);
  Serial.print(" synced=");Serial.print(linkSynced);Serial.print(" pending=");Serial.println(pendingId);
  Serial.print("LAST_BAD ");for(unsigned i=0;i<64;i++){if(lastBadFrame[i]<16)Serial.print('0');Serial.print(lastBadFrame[i],HEX);}Serial.println();
  Serial.print("LAST_VALID ");for(unsigned i=0;i<64;i++){if(lastValidFrame[i]<16)Serial.print('0');Serial.print(lastValidFrame[i],HEX);}Serial.println();
 }
 if(client&&!client.connected())disconnectClient();
 if(pendingId&&(uint32_t)(millis()-pendingSince)>2000)disconnectClient();
 for(unsigned i=0;i<4;i++){spiTick();if(netUsed>=1400)break;delayMicroseconds(30);}
 if((uint32_t)(millis()-lastGood)>2000){disconnectClient();linkSynced=false;}
 if(netUsed&&(netUsed>=1400||(uint32_t)(millis()-lastFlush)>=5))flushNetwork();
 if((uint32_t)(millis()-lastWifiCheck)>=1000){lastWifiCheck=millis();wifiStatus=WiFi.status();}
 if(wifiStatus!=WL_CONNECTED){
  disconnectClient();serverStarted=false;
  if((uint32_t)(millis()-lastWifiTry)>=15000){lastWifiTry=millis();
   wifiStatus=WiFi.begin(ANIA_WIFI_SSID,ANIA_WIFI_PASSWORD);
  }
  return;
 }
 if(!serverStarted){server.begin();serverStarted=true;Serial.print("ANIA dual IP: ");Serial.println(WiFi.localIP());}
 if(!client){
  WiFiClient incoming=server.available();
  if(incoming){
   if(!linkSynced||(flags&LINK_BUSY)||(flags&LINK_FAULT)){incoming.stop();return;}
   client=incoming;connectedSince=millis();lineLen=0;authenticated=false;
  }
 }
 if(!client)return;
 if(!authenticated&&(uint32_t)(millis()-connectedSince)>5000){disconnectClient();return;}
 while(client.available()){
  int v=client.read();if(v<0)break;char c=(char)v;
  if(c=='\r'||c=='\n'){
   if(!lineLen)continue;line[lineLen]=0;lineLen=0;
   if(!authenticated){
    if(strncmp(line,"AUTH ",5)||!tokenMatches(line+5)){disconnectClient();return;}
    authenticated=true;client.print("ANIA_DUAL 1\n");
   }else{
    if(!pendingId && !(flags&LINK_BUSY) && !strcmp(line,"OTA26")){
     client.println("READY26");receiveUpdate();disconnectClient();return;
    }
    if(!strcmp(line,"HEALTH26")){lastRequest=millis();client.print("ANIA28 uptime=");client.print(millis()/1000);client.print(" rssi=");client.print(WiFi.RSSI());client.print(" reset=");client.println(PM->RCAUSE.reg);lineLen=0;return;}
    if(pendingId||!lcommand(line)||strlen(line)>40){disconnectClient();return;}
    lastRequest=millis();strcpy(pendingCommand,line);pendingId=accepted+1;pendingSince=millis();
    // Never accept a second command until acknowledged and output drained.
    flags|=LINK_BUSY;
   }
  }else{
   if(c<32||c>126||lineLen>=sizeof(line)-1){disconnectClient();return;}line[lineLen++]=c;
  }
 }
}
