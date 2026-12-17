// Isolated Chrome Bluetooth central. Real requestDevice chooser, service
// discovery, characteristic writes, subscription and disconnect. CDP doesn't
// inject a remote notification value, so only that inbound event is supplied
// by this test fixture. No host BLE peripherals are visible to the test.
import {strict as assert} from "node:assert";
const address="02:03:04:05:06:07";
const uuid=i=>"818fc000-7191-4918-b703-491a2a69010"+i;
export async function central(page,io,{install=true}={}){
  const chooser=await page.context().newCDPSession(page);
  const cdp=await page.context().browser().newBrowserCDPSession();
  const bt=(cmd,args={})=>cdp.send("BluetoothEmulation."+cmd,args);
  const advertise=()=>bt("simulateAdvertisement",{entry:{deviceAddress:address,rssi:-42,scanRecord:{name:"micaOS",uuids:[uuid(0)],appearance:192,txPower:2,manufacturerData:[]}}});
  await chooser.send("DeviceAccess.enable");
  await bt("enable",{state:"powered-on",leSupported:true});
  await bt("simulatePreconnectedPeripheral",{address,name:"micaOS",manufacturerData:[],knownServiceUuids:[uuid(0)]});
  // Chromium discards the emulated attribute table on a simulated link
  // loss. A real peripheral exposes its service again on the next link.
  let rx,tx;
  const services=async()=>{
    const {serviceId}=await bt("addService",{address,serviceUuid:uuid(0)});
    const add=async(i,properties)=>(await bt("addCharacteristic",{serviceId,characteristicUuid:uuid(i),properties})).characteristicId;
    rx=await add(1,{write:true,writeWithoutResponse:true});tx=await add(2,{notify:true});
    await bt("addDescriptor",{characteristicId:tx,descriptorUuid:"00002902-0000-1000-8000-00805f9b34fb"});
  };
  if(install)await services();
  const history=[],selected=new Set();
  chooser.on("DeviceAccess.deviceRequestPrompted",async({id,devices})=>{
    if(selected.has(id))return;
    const mica=devices.find(d=>d.name==="micaOS")||(devices.length===1&&!devices[0].name?devices[0]:null);
    if(!mica){setTimeout(()=>{if(!selected.has(id))advertise().catch(()=>{})},200);return}
    selected.add(id);history.push("selected");
    await chooser.send("DeviceAccess.selectPrompt",{id,deviceId:mica.id});
  });
  cdp.on("BluetoothEmulation.gattOperationReceived",async({address:target,type})=>{
    assert.equal(target,address);history.push(type);
    if(type==="connection")await io("connect");
    await bt("simulateGATTOperationResponse",{address,type,code:0});
  });
  cdp.on("BluetoothEmulation.characteristicOperationReceived",async({characteristicId,type,data,writeType})=>{
    history.push(type);let code=0;
    if(type==="write"){
      assert.equal(characteristicId,rx);
      assert.equal(writeType,"write-with-response");
      const bytes=Buffer.from(data,"base64");assert(bytes.length<=172);
      code=await io("write",bytes);
    }else if(type==="subscribe-to-notifications"){
      assert.equal(characteristicId,tx);code=await io("subscribe");
    }else assert.equal(type,"unsubscribe-from-notifications");
    await bt("simulateCharacteristicOperationResponse",{characteristicId,type,code});
  });
  await page.addInitScript(()=>{
    const proto=BluetoothRemoteGATTCharacteristic.prototype,start=proto.startNotifications;
    let receiver;
    proto.startNotifications=async function(){
      const result=await start.call(this);
      receiver=this;return result;
    };
    window.remoteNotification=encoded=>{
      const bytes=Uint8Array.from(atob(encoded),c=>c.charCodeAt(0));
      Object.defineProperty(receiver,"value",{configurable:true,value:new DataView(bytes.buffer)});
      receiver.dispatchEvent(new Event("characteristicvaluechanged"));
    };
  });
  return {history,notify:bytes=>page.evaluate(b=>window.remoteNotification(b),bytes.toString("base64")),
    drop:()=>bt("simulateGATTDisconnection",{address}),advertise,services};
}
