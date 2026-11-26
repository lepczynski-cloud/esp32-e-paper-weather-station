'use strict';
// Browser-only, ephemeral USB provisioning. Passwords are NOT sent over HTTP,
// written to localStorage, included in generated firmware, or logged to console.
const form = document.querySelector('#nodeConfigForm');
const output = document.querySelector('#nodeSetupStatus');
const writeButton = document.querySelector('#writeNodeConfig');
const charset = 'ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789';
function strongPassword(len = 24) {
  const bytes = new Uint32Array(len);
  crypto.getRandomValues(bytes);
  return Array.from(bytes, value => charset[value % charset.length]).join('');
}
form.elements.apiPassword.value = strongPassword();
document.querySelector('#generateApiPassword').addEventListener('click', () => {
  form.elements.apiPassword.value = strongPassword();
  output.textContent = 'New random API key generated. Copy it into the weather station node list after provisioning.';
});
document.querySelector('#copyApiPassword').addEventListener('click', async () => {
  try {
    await navigator.clipboard.writeText(form.elements.apiPassword.value);
    output.textContent = 'API password copied. Paste it in the matching station node entry. Avoid sharing it publicly.';
  } catch {output.textContent = 'Clipboard unavailable. Use your browser’s password visibility option to copy manually.';}
});
function parseIpv4(value) {
  const parts = String(value).split('.');
  if (parts.length !== 4 || parts.some(part => !/^\d{1,3}$/.test(part) || Number(part) > 255)) throw Error('Invalid IPv4 address: ' + value);
  return parts.map(Number);
}
function validate() {
  const d = Object.fromEntries(new FormData(form).entries());
  for (const field of ['ip','gateway','subnet','dns']) parseIpv4(d[field]);
  const ip=parseIpv4(d.ip),gateway=parseIpv4(d.gateway),mask=parseIpv4(d.subnet);
  if (!((ip[0]===192&&ip[1]===168)||(ip[0]===172&&ip[1]>=16&&ip[1]<=31)||ip[0]===10)) throw Error('Use a private IPv4 address');
  if (ip.every((value,i) => value===gateway[i])) throw Error('Node IP and router IP must be different');
  if (!ip.every((value,i) => ((value&mask[i])===(gateway[i]&mask[i])))) throw Error('Node and gateway must be in the same subnet');
  if (d.apiPassword.length<12||d.apiPassword.length>64) throw Error('API password must be 12–64 characters');
  if (d.wifiPassword.length<8||d.wifiPassword.length>63) throw Error('Wi-Fi password must be 8–63 characters');
  for (const value of Object.values(d)) if (/[\r\n\x00-\x1f]/.test(value)) throw Error('Control characters are not allowed');
  return {command:'configure',...d};
}
async function writeConfiguration() {
  const cfg=validate();
  if (!('serial' in navigator)) throw Error('Web Serial requires desktop Chrome or Edge over HTTPS');
  // This is always initiated by an explicit click: the browser asks permission.
  const port=await navigator.serial.requestPort();
  let reader, writer;
  try {
    await port.open({baudRate:115200,bufferSize:2048});
    output.textContent='USB port opened. Sending static IPv4 configuration...';
    const encoder=new TextEncoder(),decoder=new TextDecoder();
    writer=port.writable.getWriter();
    // Some boards reset upon connecting to the serial port.
    await new Promise(resolve=>setTimeout(resolve,1200));
    await writer.write(encoder.encode(JSON.stringify(cfg)+'\n'));
    writer.releaseLock();writer=null;
    reader=port.readable.getReader();
    let buffer='';
    const deadline=Date.now()+12000;
    while (Date.now()<deadline) {
      const result=await Promise.race([
        reader.read(),
        new Promise((_,reject)=>setTimeout(()=>reject(Error('Timed out waiting for node acknowledgement')),Math.max(1000,deadline-Date.now())))
      ]);
      if (result.done) break;
      buffer+=decoder.decode(result.value,{stream:true});
      while (buffer.includes('\n')) {
        const i=buffer.indexOf('\n');const line=buffer.slice(0,i).trim();buffer=buffer.slice(i+1);
        if (!line.startsWith('{')) continue;
        let response;
        try {response=JSON.parse(line)} catch {continue}
        if (typeof response.ok!=='boolean') continue;
        if (!response.ok) throw Error(response.message||'Configuration rejected by ESP32-C3');
        output.textContent=`Saved to ${response.node}, static IP ${response.ip}. ESP32-C3 is restarting. Add this IP and API password to your main station's node list.`;
        return;
      }
    }
    throw Error('No acknowledgement. Check the USB port, press RESET and try again.');
  } finally {
    if(reader){try {await reader.cancel()}catch {} try{reader.releaseLock()}catch {}}
    if(writer){try{writer.releaseLock()}catch {}}
    try{await port.close()}catch {}
  }
}
writeButton.addEventListener('click',async()=>{
  writeButton.disabled=true;
  try {await writeConfiguration()}
  catch(error){output.textContent='USB setup: '+error.message}
  finally {writeButton.disabled=false}
});
