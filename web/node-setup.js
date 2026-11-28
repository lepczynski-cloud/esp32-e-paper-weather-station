'use strict';
// Browser-only USB provisioning. Wi-Fi credentials and node secrets stay in
// this tab and are sent directly to the connected ESP32-C3 over Web Serial.
const form = document.querySelector('#nodeConfigForm');
const output = document.querySelector('#nodeSetupStatus');
const writeButton = document.querySelector('#writeNodeConfig');
const verifyButton = document.querySelector('#verifyNodeConfig');
const staticFields = document.querySelector('#staticNetworkFields');
const modeSelect = form.elements.networkMode;
let lastProfile = null;

function randomSecret() {
  const bytes = new Uint8Array(32);
  crypto.getRandomValues(bytes);
  return [...bytes].map(value => value.toString(16).padStart(2, '0')).join('');
}
form.elements.secret.value = randomSecret();

function parseIpv4(value) {
  const parts = String(value).split('.');
  if (parts.length !== 4 || parts.some(part => !/^\d{1,3}$/.test(part) || Number(part) > 255)) {
    throw Error('Invalid IPv4 address: ' + value);
  }
  return parts.map(Number);
}

function validate() {
  const data = Object.fromEntries(new FormData(form).entries());
  const useStatic = data.networkMode === 'static';
  if (data.wifiPassword.length < 8 || data.wifiPassword.length > 63) {
    throw Error('Wi-Fi password must be 8-63 characters');
  }
  if (!/^[a-f0-9]{64}$/i.test(data.secret)) throw Error('Node secret is invalid');
  if (Number(data.sampleSeconds) < 15 || Number(data.sampleSeconds) > 3600) {
    throw Error('Sample interval must be 15-3600 seconds');
  }
  if (useStatic) {
    for (const field of ['ip', 'gateway', 'subnet', 'dns']) parseIpv4(data[field]);
    const ip = parseIpv4(data.ip), gateway = parseIpv4(data.gateway), mask = parseIpv4(data.subnet);
    if (!((ip[0] === 192 && ip[1] === 168) || (ip[0] === 172 && ip[1] >= 16 && ip[1] <= 31) || ip[0] === 10)) {
      throw Error('Static IP must be a private IPv4 address');
    }
    if (ip.every((value, index) => value === gateway[index])) throw Error('Node IP and router IP must differ');
    if (!ip.every((value, index) => ((value & mask[index]) === (gateway[index] & mask[index])))) {
      throw Error('Node and gateway must be in the same subnet');
    }
  }
  for (const value of Object.values(data)) {
    if (/[\r\n\x00-\x1f]/.test(String(value))) throw Error('Control characters are not allowed');
  }
  return {
    command: 'configure',
    ssid: data.ssid,
    wifiPassword: data.wifiPassword,
    nodeName: data.nodeName,
    insideName: data.insideName,
    outsideName: data.outsideName,
    secret: data.secret,
    sampleSeconds: Number(data.sampleSeconds),
    useStatic,
    ip: useStatic ? data.ip : '',
    gateway: useStatic ? data.gateway : '',
    subnet: useStatic ? data.subnet : '',
    dns: useStatic ? data.dns : ''
  };
}

function profileFrom(config, response) {
  return {
    schema: 2,
    type: 'epaper-weather-node',
    createdAt: new Date().toISOString(),
    firmware: response.firmware || '4.4.0',
    id: response.nodeId,
    name: config.nodeName,
    host: response.hostname,
    insideLabel: config.insideName,
    outsideLabel: config.outsideName,
    secret: config.secret,
    networkMode: response.networkMode,
    configuredIp: response.ip || ''
  };
}

function downloadProfile(profile) {
  const safe = String(profile.name || 'sensor-node').toLowerCase().replace(/[^a-z0-9_-]+/g, '-').replace(/^-+|-+$/g, '') || 'sensor-node';
  const blob = new Blob([JSON.stringify(profile, null, 2) + '\n'], {type: 'application/json'});
  const link = document.createElement('a');
  link.href = URL.createObjectURL(blob);
  link.download = `${safe}-${String(profile.id).toLowerCase()}.node.json`;
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(link.href), 1500);
}

async function readJsonLine(reader, timeoutMs) {
  const decoder = new TextDecoder();
  let buffer = '';
  const deadline = Date.now() + timeoutMs;
  while (Date.now() < deadline) {
    const result = await Promise.race([
      reader.read(),
      new Promise((_, reject) => setTimeout(() => reject(Error('Timed out waiting for the ESP32-C3')), Math.max(800, deadline - Date.now())))
    ]);
    if (result.done) break;
    buffer += decoder.decode(result.value, {stream: true});
    while (buffer.includes('\n')) {
      const index = buffer.indexOf('\n');
      const line = buffer.slice(0, index).trim();
      buffer = buffer.slice(index + 1);
      if (!line.startsWith('{')) continue;
      try {
        const response = JSON.parse(line);
        if (typeof response.ok === 'boolean') return response;
      } catch {}
    }
  }
  throw Error('No JSON acknowledgement received. Press RESET and try again.');
}

async function withSerial(command, statusText, timeoutMs = 15000) {
  if (!('serial' in navigator)) throw Error('Web Serial requires desktop Chrome or Edge over HTTPS');
  const port = await navigator.serial.requestPort();
  let reader, writer;
  try {
    await port.open({baudRate: 115200, bufferSize: 4096});
    output.textContent = statusText;
    await new Promise(resolve => setTimeout(resolve, 1200));
    writer = port.writable.getWriter();
    await writer.write(new TextEncoder().encode(JSON.stringify(command) + '\n'));
    writer.releaseLock();
    writer = null;
    reader = port.readable.getReader();
    return await readJsonLine(reader, timeoutMs);
  } finally {
    if (reader) { try { await reader.cancel(); } catch {} try { reader.releaseLock(); } catch {} }
    if (writer) { try { writer.releaseLock(); } catch {} }
    try { await port.close(); } catch {}
  }
}

async function configureNode() {
  const config = validate();
  const response = await withSerial(config, 'USB connected. Writing settings and verifying NVS...', 18000);
  if (!response.ok) throw Error(response.message || 'Configuration rejected by ESP32-C3');
  if (!response.nodeId || !response.hostname) throw Error('The node acknowledgement is incomplete');
  lastProfile = profileFrom(config, response);
  downloadProfile(lastProfile);
  output.innerHTML = `<strong>Configuration saved.</strong> Node ID ${response.nodeId}, host ${response.hostname}. A pairing profile was downloaded. Import that file in the weather station Settings tab. The ESP32-C3 is restarting and will join Wi-Fi using ${response.networkMode.toUpperCase()}.`;
  verifyButton.disabled = false;
}

async function verifyNode() {
  const response = await withSerial({command: 'status'}, 'Reading node status over USB...', 12000);
  if (!response.ok) throw Error(response.message || 'Node status failed');
  const sensor = `${response.insideFresh ? 'sensor 1 OK' : 'sensor 1 waiting/unavailable'}, ${response.outsideFresh ? 'sensor 2 OK' : 'sensor 2 waiting/unavailable'}`;
  output.innerHTML = `<strong>Node verified.</strong> Configured: ${response.configured ? 'yes' : 'no'}, Wi-Fi: ${response.wifiConnected ? 'connected' : 'not connected'}, IP: ${response.ip || 'not assigned yet'}, host: ${response.hostname}, ${sensor}.`;
}

modeSelect.addEventListener('change', () => {
  const staticMode = modeSelect.value === 'static';
  staticFields.hidden = !staticMode;
  staticFields.querySelectorAll('input').forEach(input => input.required = staticMode);
});
modeSelect.dispatchEvent(new Event('change'));

document.querySelector('#regenerateNodeSecret').addEventListener('click', () => {
  form.elements.secret.value = randomSecret();
  output.textContent = 'A new device secret was generated. It will be stored in the node and its downloaded pairing profile.';
});

writeButton.addEventListener('click', async () => {
  writeButton.disabled = true;
  try { await configureNode(); }
  catch (error) { output.textContent = 'USB setup: ' + error.message; }
  finally { writeButton.disabled = false; }
});

verifyButton.addEventListener('click', async () => {
  verifyButton.disabled = true;
  try { await verifyNode(); }
  catch (error) { output.textContent = 'USB verification: ' + error.message; }
  finally { verifyButton.disabled = false; }
});
