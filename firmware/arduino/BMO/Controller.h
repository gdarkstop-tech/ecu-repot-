#pragma once
#include <atomic>
#include <Preferences.h>
struct PadState {int x=0,y=0,rx=0,ry=0;uint16_t buttons=0;uint8_t hat=0;uint32_t at=0;bool valid=false;};
static constexpr uint16_t PA=1,PB=2,PX=8,PY=16,PLB=64,PRB=128,PMENU=2048;
static PadState padData[2];static NimBLEClient* padClient[2]={};
static NimBLERemoteCharacteristic* padReport[2]={};
static portMUX_TYPE padMux=portMUX_INITIALIZER_UNLOCKED;
static String padAddress[2];static int padType[2]={0,0};
static void padNotify(NimBLERemoteCharacteristic* c,uint8_t* p,size_t n,bool){
  int i=c==padReport[0]?0:c==padReport[1]?1:-1;if(i<0)return;
  PadState s;
  // HID report ID 1, Xbox BLE firmware 5.x descriptor, payload excludes report ID.
  if(n==16 && (p[12]&15)<=8){s.x=int(le16(p))-32768;s.y=int(le16(p+2))-32768;s.rx=int(le16(p+4))-32768;s.ry=int(le16(p+6))-32768;s.hat=p[12]&15;s.buttons=le16(p+13)&0x7fff;s.valid=true;s.at=millis();}
  portENTER_CRITICAL(&padMux);padData[i]=s;portEXIT_CRITICAL(&padMux);
}
static PadState getPad(int i){PadState s;portENTER_CRITICAL(&padMux);s=padData[i];portEXIT_CRITICAL(&padMux);if(!padClient[i]||!padClient[i]->isConnected()||millis()-s.at>300)s.valid=false;if(!s.valid)s=PadState{};return s;}
static void clearPad(int i){portENTER_CRITICAL(&padMux);padData[i]=PadState{};portEXIT_CRITICAL(&padMux);}
static bool bindPad(int i,const NimBLEAdvertisedDevice* dev){
  if(!dev)return false;
  if(padClient[i]&&padClient[i]->isConnected())return true;
  if(!padClient[i])padClient[i]=NimBLEDevice::createClient();if(!padClient[i])return false;
  clearPad(i);padReport[i]=nullptr;
  auto c=padClient[i];c->setConnectTimeout(5000);c->setConnectionParams(12,24,0,150);
  if(!c->connect(dev))return false;
  if(!c->secureConnection()){c->disconnect();return false;}
  auto svc=c->getService("1812");if(!svc){c->disconnect();return false;}
  // Locate report via 0x2908 Report Reference, not just the first HID characteristic.
  for(auto chr:svc->getCharacteristics(true)){
    if(chr->getUUID()!=NimBLEUUID("2a4d")||!chr->canNotify())continue;
    auto d=chr->getDescriptor(NimBLEUUID("2908"));if(!d)continue;auto v=d->readValue();
    if(v.size()!=2||v.data()[0]!=1||v.data()[1]!=1)continue;
    padReport[i]=chr;if(chr->subscribe(true,padNotify)){padAddress[i]=dev->getAddress().toString().c_str();Preferences prefs;if(prefs.begin("bmo18pads",false)){prefs.putString(i?"p2":"p1",padAddress[i]);prefs.end();}Serial.printf("P%d paired; verify PADSTATUS and input layout\n",i+1);return true;}padReport[i]=nullptr;
  }c->disconnect();return false;
}
static void pairPad(int i,bool knownOnly=false){
  if(!bleInitialized){NimBLEDevice::init("BMO-V18");NimBLEDevice::setSecurityAuth(true,false,true);NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);bleInitialized=true;}
  auto scan=NimBLEDevice::getScan();scan->setActiveScan(true);scan->setMaxResults(35);scan->clearResults();
  Serial.printf("P%d scan: hold Xbox pair button; motors off\n",i+1);auto results=scan->getResults(4500,false);
  bool ok=false;int matches=0;const NimBLEAdvertisedDevice* candidate=nullptr;
  for(int j=0;j<results.getCount();++j){auto d=results.getDevice(j);if(!d)continue;String name=d->getName().c_str(),addr=d->getAddress().toString().c_str();name.toLowerCase();
    if(addr==padAddress[1-i])continue;
    if(knownOnly?addr==padAddress[i]:name.indexOf("xbox")>=0){candidate=d;++matches;}}
  if(matches==1)ok=bindPad(i,candidate);scan->clearResults();
  if(!ok)Serial.printf("P%d pair failed (candidates %d); only one new Xbox should advertise\n",i+1,matches);
}
static void printPads(){for(int i=0;i<2;i++){auto p=getPad(i);Serial.printf("P%d conn=%d fresh=%d x=%d y=%d rx=%d ry=%d hat=%u buttons=%04x\n",i+1,padClient[i]&&padClient[i]->isConnected(),p.valid,p.x,p.y,p.rx,p.ry,p.hat,p.buttons);}}
static bool driveMode=false,driveArmed=false,driveNeutral=false;
static bool motorTaskReady=false;
static std::atomic<uint32_t> motorLeaseAt{0};
static void disarmDrive(){driveArmed=false;driveNeutral=false;motorRequest.store(0);}
static int axisDuty(int a){if(abs(a)<6500)return 0;return constrain(a*125/32768,-125,125);}
static void motorTask(void*){
  int lastL=0,lastR=0;uint32_t zeroSince=millis();
  for(;;){uint32_t req=motorRequest.load();int l=0,r=0;
    if(digitalRead(14)==LOW){motorRequest.store(0);req=0;}
    if(req&&millis()-motorLeaseAt.load()<=150){l=int(req&255)-128;r=int((req>>8)&255)-128;}
    if(l*lastL<0||r*lastR<0){l=r=0;zeroSince=millis();}
    if((l||r)&&millis()-zeroSince<80){l=r=0;}
    if(!l&&!r&&(lastL||lastR))zeroSince=millis();
    if(l!=lastL||r!=lastR){drivePair(39,40,abs(l),(l<0)!=reverseA);drivePair(41,42,abs(r),(r<0)!=reverseB);lastL=l;lastR=r;}
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}
static void updateDrive(){
  if(digitalRead(14)==LOW){disarmDrive();return;}
  if(!driveMode||!driveArmed||!BMO_MOTOR_TEST_ENABLED||!pwmReady||!motorTaskReady||micActive||audioActive||netBusy||!rangeClear()){motorRequest.store(0);if(driveArmed&&!rangeClear())disarmDrive();return;}
  PadState p=getPad(0);if(!p.valid){disarmDrive();return;}
  if(!(p.buttons&PLB)){motorRequest.store(0);if(abs(p.x)<6500&&abs(p.y)<6500)driveNeutral=true;else driveNeutral=false;return;}
  if(!driveNeutral){motorRequest.store(0);return;}
  int throttle=axisDuty(-p.y),steer=axisDuty(p.x);int l=constrain(throttle+steer,-125,125),r=constrain(throttle-steer,-125,125);
  motorLeaseAt.store(millis());motorRequest.store((l||r)?uint32_t((l+128)|((r+128)<<8)):0);
}

static void loadPads(){Preferences p;if(p.begin("bmo18pads",true)){padAddress[0]=p.getString("p1", "");padAddress[1]=p.getString("p2", "");p.end();}}
