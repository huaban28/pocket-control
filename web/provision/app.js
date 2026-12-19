"use strict";

const SERVICE_UUID = "8df0c100-9c7a-4a84-aee7-55ec7f680000";
const INFO_UUID = "8df0c100-9c7a-4a84-aee7-55ec7f680001";
const RX_UUID = "8df0c100-9c7a-4a84-aee7-55ec7f680002";
const STATUS_UUID = "8df0c100-9c7a-4a84-aee7-55ec7f680003";
const KEY_CONTEXT = "AI-PASSPORT-HA-V1";
const PROTOCOL_VERSION = 1;
const PACKET_MAX = 1536;
const DATA_BYTES_PER_FRAME = 18;

const connectButton = document.querySelector("#connect-button");
const submitButton = document.querySelector("#submit-button");
const form = document.querySelector("#provision-form");
const connectionStatus = document.querySelector("#connection-status");
const formStatus = document.querySelector("#form-status");
const compatibilityNote = document.querySelector("#compatibility-note");
const portalStep = document.querySelector("#portal-step");
const portalStatus = document.querySelector("#portal-status");

let device = null;
let rxCharacteristic = null;
let statusCharacteristic = null;
let sessionSalt = null;
let completed = false;

const statusMessages = {
  starting: "设备正在启动蓝牙。",
  ready: "设备已就绪，可以写入配置。",
  connected: "浏览器已连接设备。",
  receiving: "正在传输加密配置。",
  processing: "设备正在检查配置。",
  saved: "配置已保存，设备正在重启。",
  bad_code: "配对码不正确，请核对设备屏幕。",
  invalid_config: "设备拒绝了配置，请检查字段。",
  storage_error: "设备无法保存配置，请重新尝试。",
  protocol_error: "传输不完整，请断开后重新连接。",
  expired: "配对码已过期，请在设备上按 OK 生成新码。",
  ble_error: "设备蓝牙启动失败，请在设备上按 OK 重试。",
};

function setFormStatus(message, isError = false) {
  formStatus.textContent = message;
  formStatus.classList.toggle("is-error", isError);
}

function supportsWebBluetooth() {
  return window.isSecureContext && "bluetooth" in navigator;
}

if (!supportsWebBluetooth()) {
  compatibilityNote.hidden = false;
  compatibilityNote.textContent = window.isSecureContext
    ? "当前浏览器不支持 Web Bluetooth，请使用桌面版或 Android 版 Chrome / Edge。"
    : "此页面需要通过 HTTPS 或 localhost 打开后才能使用蓝牙。";
  connectButton.disabled = true;
}

function decodeDataView(view) {
  return new TextDecoder().decode(
    new Uint8Array(view.buffer, view.byteOffset, view.byteLength),
  );
}

function handleDeviceStatus(status) {
  if (statusMessages[status]) setFormStatus(statusMessages[status], status.includes("error") || status === "bad_code" || status === "invalid_config");
  if (status === "saved") {
    completed = true;
    submitButton.disabled = true;
    document.querySelector("#wifi-password").value = "";
    document.querySelector("#ha-token").value = "";
    portalStep.hidden = false;
    portalStatus.textContent = "设备重启后会先检查网络；若屏幕出现门户提示，请按此步骤认证。";
  }
}

function onStatusNotification(event) {
  handleDeviceStatus(decodeDataView(event.target.value));
}

function onDisconnected() {
  rxCharacteristic = null;
  statusCharacteristic = null;
  sessionSalt = null;
  submitButton.disabled = true;
  connectionStatus.textContent = completed ? "配置完成，设备已重启" : "连接已断开";
  if (!completed) setFormStatus("连接已断开，请重新连接。", true);
}

async function connectDevice() {
  completed = false;
  connectButton.disabled = true;
  connectionStatus.textContent = "正在选择设备";
  try {
    device = await navigator.bluetooth.requestDevice({
      filters: [{ services: [SERVICE_UUID] }],
    });
    device.addEventListener("gattserverdisconnected", onDisconnected);
    connectionStatus.textContent = "正在建立连接";
    const server = await device.gatt.connect();
    const service = await server.getPrimaryService(SERVICE_UUID);
    const [infoCharacteristic, rx, status] = await Promise.all([
      service.getCharacteristic(INFO_UUID),
      service.getCharacteristic(RX_UUID),
      service.getCharacteristic(STATUS_UUID),
    ]);
    const info = await infoCharacteristic.readValue();
    if (info.byteLength !== 17 || info.getUint8(0) !== PROTOCOL_VERSION) {
      throw new Error("设备配网协议版本不兼容。");
    }
    sessionSalt = new Uint8Array(info.buffer.slice(info.byteOffset + 1, info.byteOffset + 17));
    rxCharacteristic = rx;
    statusCharacteristic = status;
    await statusCharacteristic.startNotifications();
    statusCharacteristic.addEventListener("characteristicvaluechanged", onStatusNotification);
    connectionStatus.textContent = `已连接：${device.name || "AI Passport"}`;
    submitButton.disabled = false;
    handleDeviceStatus(decodeDataView(await statusCharacteristic.readValue()));
  } catch (error) {
    connectionStatus.textContent = "连接失败";
    setFormStatus(error.message || "无法连接设备。", true);
  } finally {
    connectButton.disabled = !supportsWebBluetooth();
  }
}

function normalizedCode() {
  return document.querySelector("#pairing-code").value
    .toUpperCase()
    .replace(/[^0-9A-F]/g, "");
}

function collectConfig() {
  const wifiSsid = document.querySelector("#wifi-ssid").value.trim();
  const wifiPassword = document.querySelector("#wifi-password").value;
  const haUrl = document.querySelector("#ha-url").value.trim().replace(/\/+$/, "");
  const haToken = document.querySelector("#ha-token").value.trim();
  const entities = [...document.querySelectorAll(".entity-input")]
    .map((input) => input.value.trim())
    .filter(Boolean);
  const code = normalizedCode();

  if (!wifiSsid || new TextEncoder().encode(wifiSsid).byteLength > 32) throw new Error("Wi‑Fi 名称不能为空，且不能超过 32 字节。");
  if (new TextEncoder().encode(wifiPassword).byteLength > 64) throw new Error("Wi‑Fi 密码不能超过 64 字节。");
  if (!/^https?:\/\/[^\s]+$/i.test(haUrl)) throw new Error("Home Assistant 地址必须以 http:// 或 https:// 开头。");
  if (!haToken || /\s/.test(haToken)) throw new Error("请填写有效的 Long‑Lived Access Token。");
  if (entities.length === 0) throw new Error("至少填写一个实体 ID。");
  if (entities.some((id) => !/^[a-z0-9_]+\.[a-z0-9_]+$/.test(id))) throw new Error("实体 ID 格式应为 domain.object_id，且使用小写字母、数字或下划线。");
  if (!/^[0-9A-F]{12}$/.test(code)) throw new Error("请输入设备屏幕上的 12 位配对码。");

  return {
    code,
    payload: {
      version: 1,
      wifi_ssid: wifiSsid,
      wifi_password: wifiPassword,
      ha_url: haUrl,
      ha_token: haToken,
      entities,
    },
  };
}

function concatenate(...arrays) {
  const output = new Uint8Array(arrays.reduce((sum, item) => sum + item.length, 0));
  let offset = 0;
  for (const array of arrays) {
    output.set(array, offset);
    offset += array.length;
  }
  return output;
}

async function encryptPayload(payload, code) {
  const encoder = new TextEncoder();
  const material = concatenate(encoder.encode(KEY_CONTEXT), sessionSalt, encoder.encode(code));
  const keyBytes = await crypto.subtle.digest("SHA-256", material);
  const key = await crypto.subtle.importKey("raw", keyBytes, "AES-GCM", false, ["encrypt"]);
  const iv = crypto.getRandomValues(new Uint8Array(12));
  const plaintext = encoder.encode(JSON.stringify(payload));
  const encrypted = new Uint8Array(await crypto.subtle.encrypt({ name: "AES-GCM", iv, tagLength: 128 }, key, plaintext));
  const packet = concatenate(new Uint8Array([PROTOCOL_VERSION]), iv, encrypted);
  if (packet.length > PACKET_MAX) throw new Error("配置内容太长，无法发送到设备。");
  return packet;
}

async function writeFrame(frame) {
  if (typeof rxCharacteristic.writeValueWithResponse === "function") {
    await rxCharacteristic.writeValueWithResponse(frame);
  } else {
    await rxCharacteristic.writeValue(frame);
  }
}

async function sendPacket(packet) {
  await writeFrame(new Uint8Array([0x01, packet.length & 0xff, packet.length >> 8]));
  let sequence = 0;
  for (let offset = 0; offset < packet.length; offset += DATA_BYTES_PER_FRAME) {
    const data = packet.slice(offset, offset + DATA_BYTES_PER_FRAME);
    await writeFrame(concatenate(new Uint8Array([0x02, sequence]), data));
    sequence = (sequence + 1) & 0xff;
  }
  await writeFrame(new Uint8Array([0x03]));
}

async function waitForResult() {
  for (let attempt = 0; attempt < 24; attempt += 1) {
    await new Promise((resolve) => window.setTimeout(resolve, 250));
    if (!statusCharacteristic) {
      if (completed) return;
      throw new Error("设备在确认配置前断开连接。");
    }
    const status = decodeDataView(await statusCharacteristic.readValue());
    handleDeviceStatus(status);
    if (status === "saved") return;
    if (["bad_code", "invalid_config", "storage_error", "protocol_error", "expired"].includes(status)) {
      throw new Error(statusMessages[status]);
    }
  }
  throw new Error("设备处理超时，请检查屏幕状态后重试。");
}

async function submitConfiguration(event) {
  event.preventDefault();
  if (!rxCharacteristic || !sessionSalt) {
    setFormStatus("请先连接设备。", true);
    return;
  }
  submitButton.disabled = true;
  try {
    const { code, payload } = collectConfig();
    setFormStatus("正在加密配置…");
    const packet = await encryptPayload(payload, code);
    setFormStatus("正在写入设备，请保持页面开启…");
    await sendPacket(packet);
    setFormStatus("设备正在验证并保存配置…");
    await waitForResult();
  } catch (error) {
    setFormStatus(error.message || "配置写入失败。", true);
    if (rxCharacteristic && !completed) submitButton.disabled = false;
  }
}

connectButton.addEventListener("click", connectDevice);
form.addEventListener("submit", submitConfiguration);
