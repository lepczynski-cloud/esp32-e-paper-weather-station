'use strict';
// Browser-only USB provisioning. Wi-Fi credentials and node secrets stay in
// this browser tab and are sent directly to the connected ESP32-C3.
const form = document.querySelector('#nodeConfigForm');
const output = document.querySelector('#nodeSetupStatus');
const writeButton = document.querySelector('#writeNodeConfig');
const verifyButton = document.querySelector('#verifyNodeConfig');
const downloadButton = document.querySelector('#downloadNodeProfile');
const staticFields = document.querySelector('#staticNetworkFields');
const modeSelect = form.elements.networkMode;
const profileSessionKey = 'epaperWeatherNodePairingProfile';
const draftSessionKey = 'epaperWeatherNodePairingDraft';
const serialProtocol = 'epaper-weather-node-usb-v1';
let lastProfile = null;
let pairingDraft = null;

const sleep = milliseconds => new Promise(resolve => setTimeout(resolve, milliseconds));

function escapeHtml(value) {
  return String(value || '').replace(/[&<>"']/g, character => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
  })[character]);
}

function randomSecret() {
  const bytes = new Uint8Array(32);
  crypto.getRandomValues(bytes);
  return [...bytes].map(value => value.toString(16).padStart(2, '0')).join('');
}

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
  if (!data.ssid || data.ssid.length > 32) throw Error('Enter a valid 2.4 GHz Wi-Fi SSID');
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

function pairingFields(config) {
  return {
    nodeName: config.nodeName || 'Sensor node',
    insideName: config.insideName || 'Inside',
    outsideName: config.outsideName || 'Outside',
    secret: config.secret
  };
}

async function secretFingerprint(secret) {
  if (!crypto.subtle) throw Error('This browser cannot verify the pairing secret');
  const digest = new Uint8Array(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(secret)));
  return [...digest.slice(0, 6)].map(value => value.toString(16).padStart(2, '0')).join('');
}

async function verifyPairingDraft(response, current) {
  if (!response.secretFingerprint) throw Error('The node did not return a pairing fingerprint');
  const expected = await secretFingerprint(current.secret);
  if (response.secretFingerprint !== expected) {
    throw Error('The pairing data in this browser does not match the secret saved on this node. Reconfigure the node or use its original profile.');
  }
}

function valuesForProfile() {
  const current = pairingDraft || pairingFields(Object.fromEntries(new FormData(form).entries()));
  if (!/^[a-f0-9]{64}$/i.test(current.secret || '')) throw Error('Node secret is invalid');
  return current;
}

function rememberDraft(config) {
  pairingDraft = pairingFields(config);
  try { sessionStorage.setItem(draftSessionKey, JSON.stringify(pairingDraft)); } catch {}
}

function restoreDraft() {
  try {
    const stored = JSON.parse(sessionStorage.getItem(draftSessionKey) || 'null');
    if (stored && /^[a-f0-9]{64}$/i.test(stored.secret || '')) {
      pairingDraft = stored;
      form.elements.nodeName.value = stored.nodeName || form.elements.nodeName.value;
      form.elements.insideName.value = stored.insideName || form.elements.insideName.value;
      form.elements.outsideName.value = stored.outsideName || form.elements.outsideName.value;
      form.elements.secret.value = stored.secret;
      return true;
    }
  } catch {}
  return false;
}

function profileFrom(config, response) {
  return {
    schema: 2,
    type: 'epaper-weather-node',
    createdAt: new Date().toISOString(),
    firmware: response.firmware || '4.7.0',
    id: response.nodeId,
    name: config.nodeName,
    host: response.hostname,
    insideLabel: config.insideName,
    outsideLabel: config.outsideName,
    secret: config.secret,
    networkMode: response.networkMode || 'dhcp',
    configuredIp: response.ip || ''
  };
}

function rememberProfile(profile) {
  lastProfile = profile;
  downloadButton.disabled = false;
  try { sessionStorage.setItem(profileSessionKey, JSON.stringify(profile)); } catch {}
}

function restoreProfile() {
  try {
    const stored = JSON.parse(sessionStorage.getItem(profileSessionKey) || 'null');
    if (stored?.type === 'epaper-weather-node' && stored.id && stored.secret) {
      lastProfile = stored;
      downloadButton.disabled = false;
    }
  } catch {}
}

function downloadProfile(profile) {
  if (!profile) throw Error('No confirmed pairing profile is available yet. Configure or verify the node first.');
  const safe = String(profile.name || 'sensor-node').toLowerCase().replace(/[^a-z0-9_-]+/g, '-').replace(/^-+|-+$/g, '') || 'sensor-node';
  const blob = new Blob([JSON.stringify(profile, null, 2) + '\n'], {type: 'application/json'});
  const url = URL.createObjectURL(blob);
  const link = document.createElement('a');
  link.href = url;
  link.download = `${safe}-${String(profile.id).toLowerCase()}.node.json`;
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 3000);
}

function createLineParser() {
  return {decoder: new TextDecoder(), buffer: '', pendingRead: null, recentLines: []};
}

function rememberSerialLine(parser, line) {
  if (!line) return;
  parser.recentLines.push(line.slice(0, 240));
  if (parser.recentLines.length > 8) parser.recentLines.shift();
}

function parseChunk(parser, value) {
  const messages = [];
  parser.buffer += parser.decoder.decode(value, {stream: true});
  while (parser.buffer.includes('\n')) {
    const index = parser.buffer.indexOf('\n');
    const line = parser.buffer.slice(0, index).trim();
    parser.buffer = parser.buffer.slice(index + 1);
    rememberSerialLine(parser, line);
    if (!line.startsWith('{')) continue;
    try { messages.push(JSON.parse(line)); } catch {}
  }
  return messages;
}

async function nextSerialChunk(reader, parser, waitMs = 250) {
  if (!parser.pendingRead) {
    parser.pendingRead = reader.read()
      .then(result => ({result}))
      .catch(error => ({error}));
  }
  const event = await Promise.race([
    parser.pendingRead,
    sleep(waitMs).then(() => null)
  ]);
  if (!event) return null;
  parser.pendingRead = null;
  if (event.error) throw event.error;
  return event.result;
}

function isNodeReply(response) {
  return response && response.protocol === serialProtocol && typeof response.ok === 'boolean';
}

function serialTimeoutDetail(parser) {
  const lines = parser.recentLines.filter(Boolean);
  const joined = lines.join(' | ');
  if (/waiting for download|download mode|DOWNLOAD_BOOT/i.test(joined)) {
    return ' The selected port is in firmware-download mode. Release BOOT, press RESET once, wait five seconds and retry.';
  }
  if (joined) return ` Last serial output: ${joined.slice(-520)}`;
  return ' No application output was received. Select the normal ESP32-C3 serial port and make sure no Serial Monitor is open.';
}

async function writeSerialFrame(writer, encoded) {
  await writer.write(new Uint8Array([10]));
  const chunkSize = 64;
  for (let offset = 0; offset < encoded.length; offset += chunkSize) {
    await writer.write(encoded.slice(offset, offset + chunkSize));
    if (offset + chunkSize < encoded.length) await sleep(4);
  }
}

async function exchange(reader, writer, parser, command, acceptedReplies, timeoutMs, retryEveryMs, progress) {
  const encoded = new TextEncoder().encode(JSON.stringify(command) + '\n');
  const deadline = Date.now() + timeoutMs;
  let nextSend = 0;
  let sends = 0;
  while (Date.now() < deadline) {
    if (Date.now() >= nextSend) {
      // A leading newline clears a partial command. Chunking prevents a long
      // configuration JSON frame from overrunning a small CDC/UART RX queue.
      await writeSerialFrame(writer, encoded);
      sends += 1;
      if (progress) progress(sends, Math.max(0, deadline - Date.now()));
      nextSend = Date.now() + retryEveryMs;
    }
    const result = await nextSerialChunk(reader, parser);
    if (!result) continue;
    if (result.done) throw Error('The USB serial port closed unexpectedly');
    for (const response of parseChunk(parser, result.value)) {
      if (response?.protocol && response.protocol !== serialProtocol) {
        rememberSerialLine(parser, `Incompatible protocol: ${response.protocol}`);
      }
      if (isNodeReply(response) && acceptedReplies.includes(response.reply)) return response;
    }
  }
  throw Error('ESP32-C3 firmware did not answer over USB.' + serialTimeoutDetail(parser));
}

function portDescription(port) {
  const info = port.getInfo ? port.getInfo() : {};
  const vid = info.usbVendorId ? `VID ${info.usbVendorId.toString(16).padStart(4, '0')}` : '';
  const pid = info.usbProductId ? `PID ${info.usbProductId.toString(16).padStart(4, '0')}` : '';
  return [vid, pid].filter(Boolean).join(', ') || 'selected serial port';
}

function sameUsbIdentity(first, second) {
  const a = first?.getInfo ? first.getInfo() : {};
  const b = second?.getInfo ? second.getInfo() : {};
  if (!a.usbVendorId || !a.usbProductId || !b.usbVendorId || !b.usbProductId) return first === second;
  return a.usbVendorId === b.usbVendorId && a.usbProductId === b.usbProductId;
}

async function refreshedAuthorisedPort(previous) {
  const ports = await navigator.serial.getPorts();
  const matches = ports.filter(candidate => sameUsbIdentity(previous, candidate));
  return matches.at(-1) || previous;
}

async function closePort(port, reader, writer) {
  if (reader) {
    try { await reader.cancel(); } catch {}
    try { reader.releaseLock(); } catch {}
  }
  if (writer) {
    try { writer.releaseLock(); } catch {}
  }
  try { await port.close(); } catch {}
}

async function runSerialSession(port, command, statusText, expectedReply, commandTimeoutMs, attempt) {
  let reader;
  let writer;
  try {
    // Do not call setSignals() here. On the ESP32-C3 native USB Serial/JTAG
    // port, DTR/RTS are also reset and boot-mode controls. Toggling them can
    // put a correctly flashed node back into the ROM downloader.
    await port.open({baudRate: 115200, bufferSize: 16384});
    await sleep(650);
    if (!port.readable || !port.writable) throw Error('The selected port has no readable/writable serial interface');
    reader = port.readable.getReader();
    writer = port.writable.getWriter();
    const parser = createLineParser();
    const portText = portDescription(port);

    output.textContent = `USB attempt ${attempt}/2 opened (${portText}). No reset-control lines were changed. Waiting for the weather-node application...`;
    await exchange(
      reader,
      writer,
      parser,
      {command: 'hello'},
      ['hello', 'ready'],
      45000,
      900,
      sends => {
        if (sends % 6 === 0) output.textContent = `USB attempt ${attempt}/2: still waiting for the ESP32-C3 application on ${portText}. Do not open Serial Monitor or hold BOOT.`;
      }
    );
    output.textContent = statusText;
    return await exchange(
      reader,
      writer,
      parser,
      command,
      [expectedReply],
      commandTimeoutMs,
      2500,
      sends => {
        if (sends > 1) output.textContent = `${statusText} Retry ${sends}...`;
      }
    );
  } finally {
    await closePort(port, reader, writer);
  }
}

async function withSerial(command, statusText, expectedReply, commandTimeoutMs = 30000) {
  if (!('serial' in navigator)) throw Error('Web Serial requires desktop Chrome or Edge over HTTPS');
  let port = await navigator.serial.requestPort();
  let lastError;
  for (let attempt = 1; attempt <= 2; attempt += 1) {
    try {
      return await runSerialSession(port, command, statusText, expectedReply, commandTimeoutMs, attempt);
    } catch (error) {
      lastError = error;
      if (attempt < 2) {
        output.textContent = 'No valid firmware reply yet. Waiting for USB to settle and checking the authorised port again...';
        await sleep(1800);
        port = await refreshedAuthorisedPort(port);
      }
    }
  }
  throw Error(`${lastError?.message || 'USB communication failed'} The page tried the authorised port twice without toggling DTR/RTS. Close Serial Monitor, release BOOT, press RESET once, wait five seconds and retry.`);
}

async function configureNode() {
  const config = validate();
  rememberDraft(config);
  const response = await withSerial(config, 'ESP32-C3 detected. Writing settings and verifying NVS...', 'configure', 30000);
  if (!response.ok) throw Error(response.message || 'Configuration rejected by ESP32-C3');
  if (!response.nodeId || !response.hostname) throw Error('The node acknowledgement is incomplete');
  await verifyPairingDraft(response, pairingDraft);
  rememberProfile(profileFrom(pairingDraft, response));
  let autoDownload = true;
  try { downloadProfile(lastProfile); } catch { autoDownload = false; }
  output.innerHTML = `<strong>Configuration saved and acknowledged by the node.</strong> Node ID ${response.nodeId}, host ${response.hostname}. ${autoDownload ? 'The pairing profile download was started.' : 'Use the manual download button below.'} The manual download button remains available in this tab. The ESP32-C3 is restarting and will join <strong>${escapeHtml(config.ssid)}</strong> using ${(response.networkMode || 'dhcp').toUpperCase()}. The weather station must use the same local Wi-Fi/IoT network, and client isolation must be disabled.`;
  verifyButton.disabled = false;
}

async function verifyNode() {
  const response = await withSerial({command: 'status'}, 'ESP32-C3 detected. Reading node status...', 'status', 22000);
  if (!response.ok) throw Error(response.message || 'Node status failed');
  if (response.configured && response.nodeId && response.hostname &&
      (!lastProfile || lastProfile.id !== response.nodeId)) {
    const current = valuesForProfile();
    await verifyPairingDraft(response, current);
    rememberProfile(profileFrom(current, response));
  }
  const sensor = `${response.insideFresh ? 'sensor 1 OK' : 'sensor 1 waiting/unavailable'}, ${response.outsideFresh ? 'sensor 2 OK' : 'sensor 2 waiting/unavailable'}`;
  const profileHint = lastProfile ? ' The pairing profile can be downloaded with the manual button.' : '';
  const networkHint = response.wifiConnected
    ? ` Joined <strong>${escapeHtml(response.ssid || 'the configured Wi-Fi')}</strong>. Connect the weather station to this same LAN; client isolation must be disabled.`
    : ` The node has not joined <strong>${escapeHtml(response.ssid || 'the configured Wi-Fi')}</strong>. Check the SSID, password, 2.4 GHz coverage and router isolation settings.`;
  output.innerHTML = `<strong>Node verified.</strong> Configured: ${response.configured ? 'yes' : 'no'}, Wi-Fi: ${response.wifiConnected ? 'connected' : 'not connected'}, IP: ${response.ip || 'not assigned yet'}, host: ${response.hostname || 'not available'}, ${sensor}.${networkHint}${profileHint}`;
}

if (!restoreDraft()) form.elements.secret.value = randomSecret();
restoreProfile();

modeSelect.addEventListener('change', () => {
  const staticMode = modeSelect.value === 'static';
  staticFields.hidden = !staticMode;
  staticFields.querySelectorAll('input').forEach(input => input.required = staticMode);
});
modeSelect.dispatchEvent(new Event('change'));

document.querySelector('#regenerateNodeSecret').addEventListener('click', () => {
  form.elements.secret.value = randomSecret();
  pairingDraft = null;
  lastProfile = null;
  downloadButton.disabled = true;
  try {
    sessionStorage.removeItem(draftSessionKey);
    sessionStorage.removeItem(profileSessionKey);
  } catch {}
  output.textContent = 'A new device secret was generated. Configure the node again before importing a profile.';
});

downloadButton.addEventListener('click', () => {
  try {
    downloadProfile(lastProfile);
    output.textContent = 'Pairing profile downloaded. Import this .node.json file in the weather station Settings tab.';
  } catch (error) {
    output.textContent = 'Profile download: ' + error.message;
  }
});

writeButton.addEventListener('click', async () => {
  writeButton.disabled = true;
  verifyButton.disabled = true;
  try { await configureNode(); }
  catch (error) {
    output.textContent = 'USB setup: ' + error.message + ' If the node may already have saved the settings, use Verify node. The pairing secret and labels are preserved in this browser tab so verification can rebuild the profile.';
  }
  finally {
    writeButton.disabled = false;
    verifyButton.disabled = false;
  }
});

verifyButton.addEventListener('click', async () => {
  verifyButton.disabled = true;
  try { await verifyNode(); }
  catch (error) { output.textContent = 'USB verification: ' + error.message; }
  finally { verifyButton.disabled = false; }
});
