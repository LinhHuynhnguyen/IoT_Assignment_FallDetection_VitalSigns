#include "web_server.h"
#include "global.h"
#include "local_alert.h"
#include <WiFi.h>
#include <Preferences.h>
#include <WebServer.h>
#include <pgmspace.h>

// =========================================================================
// CẤU HÌNH WI-FI NỘI BỘ (STA) & ĐIỂM PHÁT DỰ PHÒNG (AP)
// =========================================================================
// WiFi router được nhập qua trang /settings và lưu NVS (không hard-code trong source).
// AP dự phòng dùng ap_ssid / ap_password (global.cpp), kênh phải trùng ESPNOW_CHANNEL của Node 1.
static constexpr uint8_t esp_now_channel = 11;
static bool wifi_connecting = false;
static unsigned long wifi_connect_start_ms = 0;

static WebServer server(80);

// =========================================================================
// GIAO DIỆN WEB MEDGUARD IOT TỰ CHỨA (HOẠT ĐỘNG 100% KHÔNG CẦN INTERNET)
// =========================================================================
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="vi">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>MedGuard IoT — Giám Sát Sinh Tồn Cục Bộ (Node 2)</title>
  <script src="https://cdnjs.cloudflare.com/ajax/libs/three.js/r128/three.min.js"></script>
  <script src="https://cdn.jsdelivr.net/npm/chart.js@4.4.1/dist/chart.umd.min.js"></script>
  <style>
    :root {
      --bg-navy: #071426;
      --bg-card: rgba(13, 32, 56, 0.80);
      --border-glow: rgba(37, 217, 232, 0.24);
      --electric: #258BFF;
      --cyan: #25D9E8;
      --ok: #20D99A;
      --warn: #FFC247;
      --danger: #FF4D5A;
      --text-main: #F5F8FF;
      --text-sec: #AAB9CC;
    }
    *, *::before, *::after { box-sizing: border-box; }
    html, body {
      margin: 0; padding: 0;
      font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Inter, Arial, sans-serif;
      background-color: var(--bg-navy); color: var(--text-main);
      overflow-x: hidden; min-height: 100vh; line-height: 1.45;
    }
    body.night-mode { filter: brightness(0.86) contrast(0.96) sepia(0.08); }
    .med-bg {
      background:
        radial-gradient(circle at 15% 15%, rgba(37, 139, 255, 0.16) 0%, transparent 45%),
        radial-gradient(circle at 85% 20%, rgba(37, 217, 232, 0.12) 0%, transparent 40%),
        linear-gradient(135deg, #050E1B 0%, #071426 50%, #0A1B33 100%);
      position: relative;
    }
    .med-bg::before {
      content: ""; position: fixed; inset: 0;
      background-image:
        linear-gradient(rgba(37, 217, 232, 0.035) 1px, transparent 1px),
        linear-gradient(90deg, rgba(37, 217, 232, 0.035) 1px, transparent 1px);
      background-size: 42px 42px; pointer-events: none; z-index: 0;
    }
    .glass-card {
      background: var(--bg-card); backdrop-filter: blur(14px); -webkit-backdrop-filter: blur(14px);
      border: 1px solid var(--border-glow); border-radius: 16px;
      box-shadow: 0 10px 30px rgba(0, 0, 0, 0.35), inset 0 1px 0 rgba(255, 255, 255, 0.05);
    }
    .relative { position: relative; } .absolute { position: absolute; } .fixed { position: fixed; } .sticky { position: sticky; }
    .inset-0 { inset: 0; } .top-0 { top: 0; } .top-3 { top: 0.75rem; } .top-5 { top: 1.25rem; } .top-20 { top: 5rem; }
    .right-0 { right: 0; } .right-3 { right: 0.75rem; } .right-5 { right: 1.25rem; }
    .left-0 { left: 0; } .left-3 { left: 0.75rem; } .left-1\/2 { left: 50%; } .bottom-3 { bottom: 0.75rem; }
    .-top-1 { top: -0.25rem; } .-right-1 { right: -0.25rem; }
    .-translate-x-1\/2 { transform: translateX(-50%); } .-translate-x-full { transform: translateX(-100%); }
    .z-0 { z-index: 0; } .z-10 { z-index: 10; } .z-20 { z-index: 20; } .z-30 { z-index: 30; } .z-40 { z-index: 40; } .z-50 { z-index: 50; }
    .flex { display: flex; } .grid { display: grid; } .block { display: block; } .inline-block { display: inline-block; } .hidden { display: none !important; }
    .flex-col { flex-direction: column; } .flex-wrap { flex-wrap: wrap; } .flex-1 { flex: 1 1 0%; } .shrink-0 { flex-shrink: 0; }
    .items-center { align-items: center; } .items-start { align-items: flex-start; } .items-baseline { align-items: baseline; }
    .justify-between { justify-content: space-between; } .justify-center { justify-content: center; } .justify-end { justify-content: flex-end; }
    .min-w-0 { min-width: 0; } .min-h-screen { min-height: 100vh; }
    .grid-cols-1 { grid-template-columns: repeat(1, minmax(0, 1fr)); }
    .grid-cols-2 { grid-template-columns: repeat(2, minmax(0, 1fr)); }
    .gap-1\.5 { gap: 0.375rem; } .gap-2 { gap: 0.5rem; } .gap-2\.5 { gap: 0.625rem; } .gap-3 { gap: 0.75rem; } .gap-3\.5 { gap: 0.875rem; } .gap-4 { gap: 1rem; } .gap-5 { gap: 1.25rem; }
    .space-y-2 > * + * { margin-top: 0.5rem; } .space-y-2\.5 > * + * { margin-top: 0.625rem; } .space-y-3 > * + * { margin-top: 0.75rem; }
    .space-y-3\.5 > * + * { margin-top: 0.875rem; } .space-y-4 > * + * { margin-top: 1rem; } .space-y-5 > * + * { margin-top: 1.25rem; } .space-y-6 > * + * { margin-top: 1.5rem; }
    .p-1 { padding: 0.25rem; } .p-1\.5 { padding: 0.375rem; } .p-2 { padding: 0.5rem; } .p-2\.5 { padding: 0.625rem; }
    .p-3 { padding: 0.75rem; } .p-3\.5 { padding-left: 0.875rem; padding-right: 0.875rem; padding-top: 0.875rem; padding-bottom: 0.875rem; }
    .p-4 { padding: 1rem; } .p-5 { padding: 1.25rem; } .p-6 { padding: 1.5rem; }
    .px-1 { padding-left: 0.25rem; padding-right: 0.25rem; } .px-2 { padding-left: 0.5rem; padding-right: 0.5rem; }
    .px-2\.5 { padding-left: 0.625rem; padding-right: 0.625rem; } .px-3 { padding-left: 0.75rem; padding-right: 0.75rem; }
    .px-3\.5 { padding-left: 0.875rem; padding-right: 0.875rem; } .px-4 { padding-left: 1rem; padding-right: 1rem; }
    .px-5 { padding-left: 1.25rem; padding-right: 1.25rem; } .px-6 { padding-left: 1.5rem; padding-right: 1.5rem; }
    .py-0\.5 { padding-top: 0.125rem; padding-bottom: 0.125rem; } .py-1 { padding-top: 0.25rem; padding-bottom: 0.25rem; }
    .py-1\.5 { padding-top: 0.375rem; padding-bottom: 0.375rem; } .py-2 { padding-top: 0.5rem; padding-bottom: 0.5rem; }
    .py-2\.5 { padding-top: 0.625rem; padding-bottom: 0.625rem; } .py-3 { padding-top: 0.75rem; padding-bottom: 0.75rem; }
    .py-3\.5 { padding-top: 0.875rem; padding-bottom: 0.875rem; }
    .pt-2 { padding-top: 0.5rem; } .pt-3 { padding-top: 0.75rem; } .pt-4 { padding-top: 1rem; }
    .pb-2 { padding-bottom: 0.5rem; } .pb-2\.5 { padding-bottom: 0.625rem; } .pb-3 { padding-bottom: 0.75rem; }
    .mt-0\.5 { margin-top: 0.125rem; } .mt-1 { margin-top: 0.25rem; } .mt-2 { margin-top: 0.5rem; } .mt-3 { margin-top: 0.75rem; } .mt-6 { margin-top: 1.5rem; }
    .mb-1 { margin-bottom: 0.25rem; } .mb-1\.5 { margin-bottom: 0.375rem; } .mb-2 { margin-bottom: 0.5rem; } .mb-2\.5 { margin-bottom: 0.625rem; }
    .mb-3 { margin-bottom: 0.75rem; } .mb-4 { margin-bottom: 1rem; } .mb-5 { margin-bottom: 1.25rem; } .mb-8 { margin-bottom: 2rem; }
    .ml-auto { margin-left: auto; } .my-2 { margin-top: 0.5rem; margin-bottom: 0.5rem; }
    .w-2 { width: 0.5rem; } .w-2\.5 { width: 0.625rem; } .w-4 { width: 1rem; } .w-5 { width: 1.25rem; } .w-6 { width: 1.5rem; }
    .w-8 { width: 2rem; } .w-10 { width: 2.5rem; } .w-11 { width: 2.75rem; } .w-14 { width: 3.5rem; } .w-20 { width: 5rem; }
    .w-72 { width: 18rem; } .w-80 { width: 20rem; } .w-full { width: 100%; } .w-fit { width: fit-content; }
    .min-w-\[18px\] { min-width: 18px; } .max-w-sm { max-width: 24rem; } .max-w-md { max-width: 28rem; }
    .h-2 { height: 0.5rem; } .h-2\.5 { height: 0.625rem; } .h-4 { height: 1rem; } .h-5 { height: 1.25rem; } .h-6 { height: 1.5rem; }
    .h-8 { height: 2rem; } .h-10 { height: 2.5rem; } .h-11 { height: 2.75rem; } .h-14 { height: 3.5rem; } .h-20 { height: 5rem; }
    .h-28 { height: 7rem; } .h-64 { height: 16rem; } .h-\[18px\] { height: 18px; } .h-\[500px\] { height: 500px; } .h-screen { height: 100vh; }
    .max-h-72 { max-height: 18rem; }
    .rounded-lg { border-radius: 0.5rem; } .rounded-xl { border-radius: 0.75rem; } .rounded-2xl { border-radius: 1rem; } .rounded-full { border-radius: 9999px; }
    .border { border-width: 1px; border-style: solid; border-color: rgba(255,255,255,0.12); }
    .border-2 { border-width: 2px; border-style: solid; }
    .border-t { border-top: 1px solid rgba(255,255,255,0.1); }
    .border-b { border-bottom: 1px solid rgba(255,255,255,0.1); }
    .border-r { border-right: 1px solid rgba(37, 217, 232, 0.2); }
    .border-l-4 { border-left-width: 4px; border-left-style: solid; }
    .text-left { text-align: left; } .text-right { text-align: right; } .text-center { text-align: center; }
    .uppercase { text-transform: uppercase; } .tracking-tight { letter-spacing: -0.025em; }
    .tracking-wider { letter-spacing: 0.05em; } .tracking-widest { letter-spacing: 0.1em; }
    .leading-tight { line-height: 1.25; } .truncate { overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
    .font-mono { font-family: ui-monospace, SFMono-Regular, Menlo, monospace; }
    .text-\[10px\] { font-size: 10px; } .text-\[11px\] { font-size: 11px; }
    .text-xs { font-size: 0.75rem; } .text-sm { font-size: 0.875rem; } .text-base { font-size: 1rem; }
    .text-lg { font-size: 1.125rem; } .text-xl { font-size: 1.25rem; } .text-2xl { font-size: 1.5rem; }
    .text-3xl { font-size: 1.875rem; } .text-5xl { font-size: 3rem; }
    .font-normal { font-weight: 400; } .font-medium { font-weight: 500; } .font-semibold { font-weight: 600; } .font-bold { font-weight: 700; } .font-extrabold { font-weight: 800; }
    .text-white { color: #FFFFFF; } .text-txtmain { color: var(--text-main); } .text-txtsec { color: var(--text-sec); }
    .text-cyanmed { color: var(--cyan); } .text-electric { color: var(--electric); }
    .text-ok { color: var(--ok); } .text-warn { color: var(--warn); } .text-danger { color: var(--danger); } .text-red-100 { color: #FEE2E2; }
    .bg-navy { background-color: var(--bg-navy); } .bg-darkblue { background-color: #0D2038; } .bg-darkblue\/80 { background-color: rgba(13, 32, 56, 0.8); }
    .bg-\[\#050E1B\] { background-color: #050E1B; } .bg-\[\#071426\] { background-color: #071426; }
    .bg-\[\#071426\]\/65 { background-color: rgba(7, 20, 38, 0.65); } .bg-\[\#071426\]\/70 { background-color: rgba(7, 20, 38, 0.70); }
    .bg-\[\#071426\]\/80 { background-color: rgba(7, 20, 38, 0.80); } .bg-\[\#071426\]\/85 { background-color: rgba(7, 20, 38, 0.85); }
    .bg-\[\#08172B\]\/95 { background-color: rgba(8, 23, 43, 0.95); }
    .bg-black\/60 { background-color: rgba(0, 0, 0, 0.6); } .bg-black\/70 { background-color: rgba(0, 0, 0, 0.7); }
    .bg-white { background-color: #FFFFFF; } .bg-white\/5 { background-color: rgba(255, 255, 255, 0.05); } .bg-white\/10 { background-color: rgba(255, 255, 255, 0.10); }
    .bg-electric { background-color: var(--electric); } .bg-cyanmed\/20 { background-color: rgba(37, 217, 232, 0.2); }
    .bg-ok { background-color: var(--ok); } .bg-ok\/15 { background-color: rgba(32, 217, 154, 0.15); } .bg-ok\/20 { background-color: rgba(32, 217, 154, 0.20); }
    .bg-warn { background-color: var(--warn); } .bg-warn\/15 { background-color: rgba(255, 194, 71, 0.15); } .bg-warn\/20 { background-color: rgba(255, 194, 71, 0.20); } .bg-warn\/25 { background-color: rgba(255, 194, 71, 0.25); }
    .bg-danger { background-color: var(--danger); } .bg-danger\/15 { background-color: rgba(255, 77, 90, 0.15); } .bg-danger\/20 { background-color: rgba(255, 77, 90, 0.20); } .bg-danger\/95 { background-color: rgba(255, 77, 90, 0.95); }
    .bg-gradient-to-br, .bg-gradient-to-tr, .bg-gradient-to-r { background-image: linear-gradient(135deg, var(--electric), var(--cyan)); }
    .border-white\/5 { border-color: rgba(255, 255, 255, 0.05); } .border-white\/10 { border-color: rgba(255, 255, 255, 0.10); } .border-white\/60 { border-color: rgba(255, 255, 255, 0.60); }
    .border-cyanmed\/15 { border-color: rgba(37, 217, 232, 0.15); } .border-cyanmed\/20 { border-color: rgba(37, 217, 232, 0.20); }
    .border-cyanmed\/25 { border-color: rgba(37, 217, 232, 0.25); } .border-cyanmed\/30 { border-color: rgba(37, 217, 232, 0.30); }
    .border-cyanmed\/40 { border-color: rgba(37, 217, 232, 0.40); }
    .border-ok\/30 { border-color: rgba(32, 217, 154, 0.30); } .border-ok\/40 { border-color: rgba(32, 217, 154, 0.40); }
    .border-warn\/30 { border-color: rgba(255, 194, 71, 0.30); } .border-warn\/40 { border-color: rgba(255, 194, 71, 0.40); } .border-warn\/50 { border-color: rgba(255, 194, 71, 0.50); }
    .border-danger { border-color: var(--danger); } .border-danger\/40 { border-color: rgba(255, 77, 90, 0.40); }
    .border-l-cyanmed { border-left-color: var(--cyan); } .border-l-ok { border-left-color: var(--ok); } .border-l-warn { border-left-color: var(--warn); } .border-l-danger { border-left-color: var(--danger); }
    .overflow-hidden { overflow: hidden; } .overflow-x-auto { overflow-x: auto; } .overflow-y-auto { overflow-y: auto; }
    .pointer-events-none { pointer-events: none; } .pointer-events-auto { pointer-events: auto; }
    .cursor-pointer { cursor: pointer; } .cursor-grab { cursor: grab; }
    button { cursor: pointer; font-family: inherit; }
    table { border-collapse: collapse; width: 100%; }
    tr { border-bottom: 1px solid rgba(255, 255, 255, 0.06); }

    @media (min-width: 640px) {
      .sm\:grid-cols-3 { grid-template-columns: repeat(3, minmax(0, 1fr)); }
      .sm\:grid-cols-12 { grid-template-columns: repeat(12, minmax(0, 1fr)); }
      .sm\:col-span-4 { grid-column: span 4 / span 4; }
      .sm\:col-span-8 { grid-column: span 8 / span 8; }
      .sm\:block { display: block; }
      .sm\:w-96 { width: 24rem; }
      .sm\:h-\[560px\] { height: 560px; }
      .sm\:text-xl { font-size: 1.25rem; }
      .sm\:text-3xl { font-size: 1.875rem; }
      .sm\:text-6xl { font-size: 3.75rem; }
    }
    @media (min-width: 768px) { .md\:grid-cols-3 { grid-template-columns: repeat(3, minmax(0, 1fr)); } }
    @media (min-width: 1024px) {
      .lg\:sticky { position: sticky; } .lg\:translate-x-0 { transform: translateX(0); } .lg\:hidden { display: none; }
      .lg\:px-7 { padding-left: 1.75rem; padding-right: 1.75rem; } .lg\:p-6 { padding: 1.5rem; }
    }
    @media (min-width: 1280px) {
      .xl\:grid-cols-2 { grid-template-columns: repeat(2, minmax(0, 1fr)); }
      .xl\:grid-cols-6 { grid-template-columns: repeat(6, minmax(0, 1fr)); }
      .xl\:grid-cols-12 { grid-template-columns: repeat(12, minmax(0, 1fr)); }
      .xl\:col-span-3 { grid-column: span 3 / span 3; }
      .xl\:col-span-9 { grid-column: span 9 / span 9; }
    }

    .nav-item {
      position: relative; display: flex; align-items: center; gap: 12px;
      padding: 12px 16px; border-radius: 12px; color: var(--text-sec);
      font-weight: 500; cursor: pointer; transition: all 0.22s ease; border: 1px solid transparent;
    }
    .nav-item:hover { color: var(--text-main); background: rgba(37, 139, 255, 0.1); transform: translateX(3px); }
    .nav-item.active {
      color: #FFFFFF;
      background: linear-gradient(90deg, rgba(37, 139, 255, 0.24) 0%, rgba(37, 217, 232, 0.12) 100%);
      border-color: rgba(37, 217, 232, 0.55); box-shadow: 0 0 16px rgba(37, 217, 232, 0.22);
    }
    .nav-item.active::before {
      content: ""; position: absolute; left: 0; top: 20%; bottom: 20%; width: 3px;
      background: var(--cyan); border-radius: 0 4px 4px 0;
    }

    @keyframes heartbeat {
      0%, 100% { transform: scale(1); }
      15% { transform: scale(1.16); }
      30% { transform: scale(1.02); }
      45% { transform: scale(1.12); }
    }
    .heart-pulse { animation: heartbeat 0.8s infinite ease-in-out; transform-origin: center; }

    @keyframes pulseDot { 0%, 100% { opacity: 1; } 50% { opacity: 0.35; } }
    .animate-pulse { animation: pulseDot 1.5s infinite ease-in-out; }

    @keyframes fallPulse {
      0%, 100% { box-shadow: 0 0 18px rgba(255, 77, 90, 0.35); border-color: rgba(255, 77, 90, 0.85); }
      50% { box-shadow: 0 0 34px rgba(255, 77, 90, 0.75); border-color: #FF4D5A; }
    }
    .fall-alert-card {
      animation: fallPulse 1.2s infinite ease-in-out;
      background: linear-gradient(145deg, rgba(60, 14, 28, 0.85), rgba(13, 32, 56, 0.85)) !important;
    }

    .view-section { display: none; }
    .view-section.active { display: block; }

    input[type="range"] { -webkit-appearance: none; appearance: none; height: 6px; border-radius: 999px; background: rgba(170, 185, 204, 0.2); outline: none; }
    input[type="range"]::-webkit-slider-thumb { -webkit-appearance: none; appearance: none; width: 18px; height: 18px; border-radius: 50%; background: var(--cyan); cursor: pointer; border: 2px solid #071426; }

    .toggle-switch { position: relative; display: inline-block; width: 46px; height: 24px; }
    .toggle-switch input { opacity: 0; width: 0; height: 0; }
    .toggle-slider { position: absolute; cursor: pointer; inset: 0; background: rgba(170, 185, 204, 0.25); transition: 0.25s; border-radius: 999px; }
    .toggle-slider:before { position: absolute; content: ""; height: 18px; width: 18px; left: 3px; bottom: 3px; background: white; transition: 0.25s; border-radius: 50%; }
    input:checked + .toggle-slider { background: var(--electric); }
    input:checked + .toggle-slider:before { transform: translateX(22px); }

    .hud-box { background: rgba(7, 20, 38, 0.78); backdrop-filter: blur(8px); border: 1px solid rgba(37, 217, 232, 0.35); border-radius: 10px; }
  </style>
</head>

<body class="med-bg text-txtmain">
  <div id="sidebarOverlay" class="fixed inset-0 bg-black/60 z-30 hidden lg:hidden" onclick="toggleSidebar(false)"></div>
  <div id="toastContainer" class="fixed top-5 right-5 z-50 flex flex-col gap-3 max-w-sm w-full pointer-events-none"></div>

  <div class="relative z-10 flex min-h-screen">
    <!-- SIDEBAR -->
    <aside id="sidebar" class="fixed lg:sticky top-0 left-0 z-40 h-screen w-72 bg-[#08172B]/95 border-r border-cyanmed/20 flex flex-col justify-between p-5 -translate-x-full lg:translate-x-0" style="transition: transform 0.3s ease;">
      <div>
        <div class="flex items-center justify-between mb-8">
          <div class="flex items-center gap-3">
            <div class="w-11 h-11 rounded-xl bg-gradient-to-br flex items-center justify-center">
              <svg class="w-6 h-6 text-white" fill="none" viewBox="0 0 24 24" stroke="currentColor" stroke-width="2.2">
                <path stroke-linecap="round" stroke-linejoin="round" d="M3 12h3.5l2.5-7 4 14 2.5-7H21" />
              </svg>
            </div>
            <div>
              <h1 class="text-lg font-extrabold tracking-tight text-white leading-tight">MedGuard IoT</h1>
              <p class="text-xs text-cyanmed font-medium">Webserver Cục Bộ • Cổng 80</p>
            </div>
          </div>
          <button class="lg:hidden text-txtsec hover:text-white p-1" onclick="toggleSidebar(false)">&times;</button>
        </div>

        <p class="text-[11px] uppercase tracking-wider text-txtsec font-semibold px-3 mb-2">Điều hướng hệ thống</p>
        <nav class="space-y-2">
          <div class="nav-item active" data-view="dashboard" onclick="switchView('dashboard')">
            <span>Trang chủ</span>
          </div>
          <div class="nav-item" data-view="monitoring3d" onclick="switchView('monitoring3d')">
            <span>Giám sát tư thế</span>
            <span class="ml-auto text-[10px] font-bold px-2 py-0.5 rounded-full bg-cyanmed/20 text-cyanmed border border-cyanmed/40">3D</span>
          </div>
          <div class="nav-item" data-view="system" onclick="switchView('system')">
            <span>Thiết bị &amp; Ngưỡng</span>
          </div>
          <div class="nav-item" data-view="analytics" onclick="switchView('analytics')">
            <span>Nhật ký cảnh báo</span>
          </div>
        </nav>

        <div class="mt-6 p-3.5 rounded-xl bg-darkblue/80 border border-cyanmed/20">
          <div class="flex items-center justify-between text-[11px] text-txtsec mb-1.5">
            <span>KIẾN TRÚC CỤC BỘ</span>
            <span class="w-2 h-2 rounded-full bg-ok animate-pulse"></span>
          </div>
          <p class="text-sm font-semibold text-white">Node 1 → ESP-NOW → Node 2</p>
          <p id="sidebarIpInfo" class="text-xs text-cyanmed mt-0.5">AP: 192.168.4.1</p>
        </div>
      </div>

      <div class="pt-4 border-t border-cyanmed/15">
        <div class="flex items-center gap-3 p-2.5 rounded-xl bg-white/5 border border-white/10">
          <div class="w-10 h-10 rounded-full bg-gradient-to-tr flex items-center justify-center font-bold text-sm text-white shrink-0">MG</div>
          <div class="min-w-0">
            <p class="text-sm font-semibold text-white truncate">Chế độ Offline LAN</p>
            <p class="text-xs text-cyanmed truncate">Hoạt động khi mất Internet</p>
          </div>
        </div>
      </div>
    </aside>

    <!-- MAIN CONTENT -->
    <div class="flex-1 flex flex-col min-w-0">
      <header class="sticky top-0 z-20 bg-[#071426]/85 border-b border-cyanmed/20 px-4 lg:px-7 py-3.5 flex flex-wrap items-center justify-between gap-3">
        <div class="flex items-center gap-3">
          <button class="lg:hidden p-2 rounded-lg bg-darkblue border border-cyanmed/25 text-white" onclick="toggleSidebar(true)">☰</button>
          <div>
            <h2 id="headerPageTitle" class="text-lg sm:text-xl font-bold text-white leading-tight">Trang chủ — Giám Sát Thời Gian Thực</h2>
            <p id="headerClock" class="text-xs text-txtsec mt-0.5">--:--:-- • Mạng nội bộ LAN (Cổng 80)</p>
          </div>
        </div>

        <div class="flex items-center flex-wrap gap-2.5">
          <div id="node2StatusBadge" class="flex items-center gap-2 px-3.5 py-2 rounded-xl text-xs font-semibold border bg-warn/15 text-warn border-warn/40">
            <span id="node2StatusDot" class="w-2.5 h-2.5 rounded-full bg-warn animate-pulse"></span>
            <span id="node2StatusText">Đang kết nối Node 2...</span>
          </div>

          <!-- Nút Bật/Tắt Còi báo động tại chỗ trên Node 2 -->
          <button id="headerBuzzerBtn" onclick="toggleBuzzer()" class="flex items-center gap-2 px-3.5 py-2 rounded-xl text-xs font-semibold bg-darkblue border border-danger/40 text-danger">
            <span id="headerBuzzerText">Còi tại chỗ: TẮT</span>
          </button>

          <div class="relative" id="notifWrapper">
            <button onclick="toggleNotificationDropdown()" class="relative p-2.5 rounded-xl bg-darkblue border border-cyanmed/25 text-txtmain">
              <span>🔔</span>
              <span id="notifUnreadBadge" class="hidden absolute -top-1 -right-1 min-w-[18px] h-[18px] px-1 rounded-full bg-danger text-[10px] font-bold text-white flex items-center justify-center">0</span>
            </button>
            <div id="notifDropdown" class="hidden absolute right-0 mt-2 w-80 sm:w-96 glass-card p-4 z-50 border border-cyanmed/40">
              <div class="flex items-center justify-between pb-2.5 mb-2.5 border-b border-white/10">
                <span class="text-sm font-bold text-white">Thông báo cảnh báo</span>
                <button onclick="markAllNotifsRead()" class="text-xs text-cyanmed">Đánh dấu đã đọc</button>
              </div>
              <div id="notifList" class="space-y-2 max-h-72 overflow-y-auto pr-1"></div>
            </div>
          </div>
        </div>
      </header>

      <main class="flex-1 p-4 lg:p-6 space-y-6">
        <!-- TÁC VỤ 1: TRANG CHỦ -->
        <section id="view-dashboard" class="view-section active space-y-5">
          <div id="dashFallBanner" class="hidden rounded-2xl p-4 bg-danger/20 border-2 border-danger flex flex-wrap items-center justify-between gap-3">
            <div class="flex items-center gap-3">
              <div class="w-10 h-10 rounded-full bg-danger flex items-center justify-center shrink-0">
                <span class="text-white font-extrabold text-lg">!</span>
              </div>
              <div>
                <h3 class="text-base font-extrabold text-white">CẢNH BÁO KHẨN CẤP: PHÁT HIỆN TÉ NGÃ TỪ NODE 1!</h3>
                <p class="text-xs text-red-100">Còi báo động Node 2 đã kích hoạt. Bấm xác nhận sau khi kiểm tra người thân.</p>
              </div>
            </div>
            <button onclick="acknowledgeFall()" class="px-4 py-2 rounded-xl bg-white text-danger font-bold text-xs">
              Xác nhận an toàn / Tắt còi
            </button>
          </div>

          <div class="grid grid-cols-1 xl:grid-cols-2 gap-5">
            <!-- KHUNG 1: NHỊP TIM & SPO2 -->
            <div class="glass-card p-5 flex flex-col justify-between">
              <div class="flex items-start justify-between gap-2 mb-3">
                <div>
                  <span class="text-xs font-semibold uppercase tracking-wider text-cyanmed">Khung 1 • MAX30102 (Node 1)</span>
                  <h3 class="text-lg font-bold text-white">Theo Dõi Nhịp Tim &amp; SpO2</h3>
                </div>
                <span id="dashHrStatusBadge" class="px-3 py-1 rounded-full text-xs font-bold bg-ok/20 text-ok border border-ok/40">Bình thường</span>
              </div>

              <div class="grid grid-cols-1 sm:grid-cols-12 gap-4 items-center my-2">
                <div class="sm:col-span-4 flex flex-col items-center justify-center p-3 rounded-2xl bg-[#071426]/65 border border-white/5">
                  <svg id="heartSvgIcon" class="w-20 h-20 heart-pulse" viewBox="0 0 64 64">
                    <path fill="#FF4D5A" d="M32 56.5C32 56.5 7 40.8 7 22.8C7 14.3 13.5 8 21.3 8C26.1 8 30.1 10.6 32 14.4C33.9 10.6 37.9 8 42.7 8C50.5 8 57 14.3 57 22.8C57 40.8 32 56.5 32 56.5Z"/>
                  </svg>
                  <span class="text-[11px] text-txtsec mt-1">Đồng bộ nhịp thực</span>
                </div>

                <div class="sm:col-span-8 flex flex-col gap-3">
                  <div class="flex items-baseline gap-2">
                    <span id="dashBpmVal" class="text-5xl sm:text-6xl font-extrabold tracking-tight text-white">0</span>
                    <span class="text-lg font-semibold text-danger">BPM</span>
                    <div class="ml-auto text-right">
                      <span class="text-xs text-txtsec block">Oxy máu (SpO2)</span>
                      <span id="dashSpo2Val" class="text-2xl font-bold text-cyanmed">0%</span>
                    </div>
                  </div>
                  <div class="w-full h-2 rounded-full bg-navy overflow-hidden">
                    <div id="dashSpo2Bar" class="h-full rounded-full bg-gradient-to-r" style="width: 98%; transition: width 0.4s;"></div>
                  </div>
                  <div class="flex items-center justify-between text-xs text-txtsec">
                    <span>Ngưỡng an toàn: <b id="dashHrRangeLabel" class="text-white">50 – 120 BPM</b></span>
                    <span>Cập nhật: <b id="dashHrUpdated" class="text-cyanmed">--:--:--</b></span>
                  </div>
                </div>
              </div>

              <div class="mt-3 rounded-xl bg-[#050E1B] border border-cyanmed/20 p-2.5">
                <div class="flex items-center justify-between text-[11px] text-txtsec mb-1 px-1">
                  <span class="flex items-center gap-1.5"><span class="w-2 h-2 rounded-full bg-ok"></span> Điện tâm đồ ECG thời gian thực</span>
                  <span>25 mm/s • Lead II</span>
                </div>
                <canvas id="ecgCanvas" class="w-full h-28 block"></canvas>
              </div>
            </div>

            <!-- KHUNG 2: PHÁT HIỆN TÉ NGÃ & VẬN ĐỘNG -->
            <div id="dashFallCard" class="glass-card p-5 flex flex-col justify-between">
              <div class="flex items-start justify-between gap-2 mb-3">
                <div>
                  <span class="text-xs font-semibold uppercase tracking-wider text-cyanmed">Khung 2 • MPU6050 &amp; TinyML (Node 1)</span>
                  <h3 class="text-lg font-bold text-white">Phát Hiện Té Ngã &amp; Vận Động</h3>
                </div>
                <span id="dashMotionSourceTag" class="px-2.5 py-1 rounded-lg text-[11px] font-semibold bg-ok/15 text-ok border border-ok/30">Nguồn: Node 1 → Node 2</span>
              </div>

              <div id="dashMotionBanner" class="rounded-2xl p-4 bg-ok/15 border border-ok/40 flex items-center justify-between gap-4 my-2">
                <div class="flex items-center gap-3.5">
                  <div id="dashMotionIconWrap" class="w-14 h-14 rounded-xl bg-ok/20 text-ok flex items-center justify-center shrink-0">
                    <span class="text-2xl font-bold">✓</span>
                  </div>
                  <div>
                    <p class="text-xs text-txtsec uppercase tracking-wider">Trạng thái hiện tại</p>
                    <h4 id="dashMotionLabel" class="text-2xl sm:text-3xl font-extrabold text-ok tracking-tight">BÌNH THƯỜNG</h4>
                    <p id="dashMotionSub" class="text-xs text-txtsec mt-0.5">Tư thế ổn định • Chưa phát hiện té ngã</p>
                  </div>
                </div>
                <div class="text-right hidden sm:block">
                  <span class="text-[11px] text-txtsec block">Trạng thái còi</span>
                  <span id="dashBuzzerStateText" class="text-base font-bold text-ok">TẮT</span>
                </div>
              </div>

              <div class="mt-2 rounded-xl bg-[#050E1B] border border-cyanmed/20 p-2.5">
                <div class="flex items-center justify-between text-[11px] text-txtsec mb-1 px-1">
                  <span>Dao động trạng thái vận động (MPU6050)</span>
                  <span id="dashAccelStatusText" class="text-ok">Ổn định</span>
                </div>
                <canvas id="accelCanvas" class="w-full h-28 block"></canvas>
              </div>
            </div>
          </div>

          <!-- KHUNG 3: TỔNG QUAN -->
          <div class="glass-card p-5">
            <div class="flex flex-wrap items-center justify-between gap-3 mb-4">
              <div>
                <span class="text-xs font-semibold uppercase tracking-wider text-cyanmed">Khung 3 • Tổng hợp phiên cục bộ</span>
                <h3 class="text-lg font-bold text-white">Tổng Quan Dữ Liệu Sức Khỏe</h3>
              </div>
            </div>

            <div class="grid grid-cols-2 md:grid-cols-3 xl:grid-cols-6 gap-3 mb-5">
              <div class="p-3.5 rounded-xl bg-[#071426]/70 border border-white/10">
                <p class="text-xs text-txtsec">Trạng thái ổn định</p>
                <p id="statStationaryCount" class="text-2xl font-extrabold text-ok mt-1">0</p>
              </div>
              <div class="p-3.5 rounded-xl bg-[#071426]/70 border border-white/10">
                <p class="text-xs text-txtsec">Phát hiện té ngã</p>
                <p id="statFallCount" class="text-2xl font-extrabold text-danger mt-1">0</p>
              </div>
              <div class="p-3.5 rounded-xl bg-[#071426]/70 border border-white/10">
                <p class="text-xs text-txtsec">Uptime Node 2</p>
                <p id="statUptime" class="text-xl font-extrabold text-cyanmed mt-1">00:00:00</p>
              </div>
              <div class="p-3.5 rounded-xl bg-[#071426]/70 border border-white/10">
                <p class="text-xs text-txtsec">Cảnh báo phiên</p>
                <p id="statAlertsToday" class="text-2xl font-extrabold text-warn mt-1">0</p>
              </div>
              <div class="p-3.5 rounded-xl bg-[#071426]/70 border border-white/10">
                <p class="text-xs text-txtsec">Nhịp tim TB</p>
                <p id="statAvgHr" class="text-2xl font-extrabold text-white mt-1">-- <span class="text-xs font-normal text-txtsec">BPM</span></p>
              </div>
              <div class="p-3.5 rounded-xl bg-[#071426]/70 border border-white/10">
                <p class="text-xs text-txtsec">Ngưỡng SpO2</p>
                <p id="statSpo2Thresh" class="text-2xl font-extrabold text-cyanmed mt-1">92%</p>
              </div>
            </div>

            <div class="h-64 w-full">
              <canvas id="dashOverviewChart"></canvas>
            </div>
          </div>
        </section>

        <!-- TÁC VỤ 2: GIÁM SÁT 3D -->
        <section id="view-monitoring3d" class="view-section space-y-5">
          <div class="grid grid-cols-1 xl:grid-cols-12 gap-5">
            <div class="xl:col-span-9 glass-card p-3 relative overflow-hidden flex flex-col">
              <div id="threeContainer" class="relative w-full h-[500px] sm:h-[560px] rounded-xl overflow-hidden bg-[#050E1B] cursor-grab">
                <div class="hud-box absolute top-3 left-3 px-3.5 py-2.5 z-10 pointer-events-none">
                  <p class="text-[10px] uppercase tracking-widest text-cyanmed font-bold">MÔ PHỎNG TƯ THẾ NGƯỜI THÂN</p>
                  <div class="flex items-center gap-2 mt-1">
                    <span id="hud3dDot" class="w-2.5 h-2.5 rounded-full bg-ok"></span>
                    <span id="hud3dStatus" class="text-base font-extrabold text-ok">BÌNH THƯỜNG</span>
                  </div>
                  <p id="hud3dUpdated" class="text-[11px] text-txtsec mt-0.5">Cập nhật: --:--:--</p>
                </div>

                <div class="hud-box absolute top-3 right-3 px-3 py-2 z-10 text-right pointer-events-none">
                  <p class="text-[10px] uppercase tracking-wider text-txtsec">Góc nhìn</p>
                  <p id="hud3dAngle" class="text-sm font-bold text-cyanmed">0°</p>
                </div>

                <div id="hud3dFallAlert" class="hidden absolute top-20 left-1/2 -translate-x-1/2 z-10 px-6 py-3 rounded-2xl bg-danger/95 border-2 border-white/60 text-center">
                  <p class="text-lg font-extrabold text-white">⚠ PHÁT HIỆN TÉ NGÃ (FALL DETECTED)</p>
                  <p class="text-xs text-red-100 mb-2">Mô hình đã chuyển sang tư thế ngã nằm trên sàn</p>
                  <button onclick="acknowledgeFall()" class="px-3.5 py-1.5 rounded-lg bg-white text-danger font-bold text-xs">Xác nhận an toàn</button>
                </div>

                <div class="absolute bottom-3 left-1/2 -translate-x-1/2 z-10 flex flex-wrap justify-center gap-1.5 hud-box p-1.5">
                  <button id="btnAutoRotate3d" onclick="toggleAutoRotate3D()" class="px-3 py-1.5 rounded-lg text-xs font-semibold bg-electric text-white">Tự xoay 360°: BẬT</button>
                  <button onclick="setCameraPreset('front')" class="px-3 py-1.5 rounded-lg text-xs font-semibold bg-white/10 text-white">Chính diện</button>
                  <button onclick="setCameraPreset('side')" class="px-3 py-1.5 rounded-lg text-xs font-semibold bg-white/10 text-white">Góc nghiêng</button>
                  <button onclick="setCameraPreset('reset')" class="px-3 py-1.5 rounded-lg text-xs font-semibold bg-white/10 text-white">Đặt lại</button>
                </div>
              </div>
            </div>

            <div class="xl:col-span-3 flex flex-col gap-4">
              <div class="glass-card p-4 space-y-3.5">
                <h3 class="text-sm font-bold uppercase tracking-wider text-cyanmed border-b border-white/10 pb-2">Thông Số Thời Gian Thực</h3>
                <div class="p-3 rounded-xl bg-[#071426]/80 border border-white/10 flex items-center justify-between">
                  <span class="text-xs text-txtsec">Nhịp tim</span>
                  <span id="panel3dHr" class="text-xl font-extrabold text-white">0 <span class="text-xs text-danger">BPM</span></span>
                </div>
                <div class="p-3 rounded-xl bg-[#071426]/80 border border-white/10 flex items-center justify-between">
                  <span class="text-xs text-txtsec">Nồng độ SpO2</span>
                  <span id="panel3dSpo2" class="text-xl font-extrabold text-cyanmed">0%</span>
                </div>
                <div class="p-3 rounded-xl bg-[#071426]/80 border border-white/10">
                  <span class="text-xs text-txtsec block">Trạng thái té ngã</span>
                  <span id="panel3dMotion" class="text-base font-bold text-ok mt-0.5 block">BÌNH THƯỜNG</span>
                </div>
                <button onclick="toggleBuzzer()" class="w-full py-2.5 px-3 rounded-xl text-xs font-bold bg-danger/20 text-danger border border-danger/40">
                  Bật / Tắt Còi Báo Động Node 2
                </button>
              </div>
            </div>
          </div>
        </section>

        <!-- TÁC VỤ 3: THIẾT BỊ & NGƯỠNG -->
        <section id="view-system" class="view-section space-y-5">
          <div class="grid grid-cols-1 xl:grid-cols-2 gap-5">
            <div class="glass-card p-5 space-y-4">
              <div class="flex items-center justify-between border-b border-white/10 pb-3">
                <div>
                  <h3 class="text-base font-bold text-white">Thông Tin Gateway Node 2 (Cổng 80)</h3>
                  <p class="text-xs text-txtsec">Truy cập trực tiếp không cần Internet</p>
                </div>
                <span class="px-3 py-1 rounded-full text-xs font-bold bg-ok/20 text-ok border border-ok/40">LAN Local</span>
              </div>

              <div class="grid grid-cols-2 gap-3 text-sm">
                <div class="p-3 rounded-xl bg-[#071426]/70 border border-white/10">
                  <span class="text-xs text-txtsec block">IP đang truy cập</span>
                  <span id="devCurrentHost" class="text-xs font-bold text-cyanmed font-mono">--</span>
                </div>
                <div class="p-3 rounded-xl bg-[#071426]/70 border border-white/10">
                  <span class="text-xs text-txtsec block">Còi báo động tại chỗ</span>
                  <button onclick="toggleBuzzer()" class="mt-1 px-3 py-1 rounded-lg text-xs font-bold bg-danger/20 text-danger border border-danger/40">Bật / Tắt Còi</button>
                </div>
                <div class="p-3 rounded-xl bg-[#071426]/70 border border-white/10">
                  <span class="text-xs text-txtsec block">Gói tin gần nhất</span>
                  <span id="devLastPacket" class="text-sm font-bold text-cyanmed">--:--:--</span>
                </div>
                <div class="p-3 rounded-xl bg-[#071426]/70 border border-white/10">
                  <span class="text-xs text-txtsec block">Xác nhận sự cố</span>
                  <button onclick="acknowledgeFall()" class="mt-1 px-3 py-1 rounded-lg text-xs font-bold bg-ok/20 text-ok border border-ok/40">Reset té ngã</button>
                </div>
              </div>
            </div>

            <div class="glass-card p-5 space-y-4">
              <h3 class="text-base font-bold text-white border-b border-white/10 pb-3">Đồng Bộ Ngưỡng Cảnh Báo Lên Node 2</h3>
              <div class="space-y-4">
                <div>
                  <div class="flex justify-between text-xs mb-1">
                    <span class="text-txtsec">Ngưỡng nhịp tim cao (glob_hr_max_threshold)</span>
                    <span id="lblHrMax" class="font-bold text-danger">120 BPM</span>
                  </div>
                  <input id="sliderHrMax" type="range" min="90" max="170" value="120" class="w-full" oninput="updateThresholdLabels()" />
                </div>
                <div>
                  <div class="flex justify-between text-xs mb-1">
                    <span class="text-txtsec">Ngưỡng SpO2 tối thiểu (glob_spo2_min_threshold)</span>
                    <span id="lblSpo2Min" class="font-bold text-warn">92 %</span>
                  </div>
                  <input id="sliderSpo2Min" type="range" min="85" max="96" value="92" class="w-full" oninput="updateThresholdLabels()" />
                </div>
                <div class="grid grid-cols-1 sm:grid-cols-2 gap-3 pt-2">
                  <div class="flex items-center justify-between p-3 rounded-xl bg-[#071426]/70 border border-white/10">
                    <span class="text-xs font-medium">Âm thanh Web</span>
                    <label class="toggle-switch"><input id="toggleWebSound" type="checkbox" checked /><span class="toggle-slider"></span></label>
                  </div>
                  <div class="flex items-center justify-between p-3 rounded-xl bg-[#071426]/70 border border-white/10">
                    <span class="text-xs font-medium">Chế độ ban đêm</span>
                    <label class="toggle-switch"><input id="toggleNightMode" type="checkbox" onchange="applyNightMode(this.checked)" /><span class="toggle-slider"></span></label>
                  </div>
                </div>
                <button onclick="saveThresholdsToNode2()" class="w-full py-2.5 rounded-xl bg-electric text-white font-bold text-sm">
                  Cập nhật ngưỡng lên Node 2
                </button>
              </div>
            </div>
          </div>
        </section>

        <!-- TÁC VỤ 4: NHẬT KÝ CẢNH BÁO -->
        <section id="view-analytics" class="view-section space-y-5">
          <div class="glass-card p-5 flex flex-wrap items-center justify-between gap-3">
            <div>
              <h3 class="text-base font-bold text-white">Nhật Ký Cảnh Báo &amp; Té Ngã Cục Bộ</h3>
              <p class="text-xs text-txtsec">Ghi nhận trực tiếp trên phiên giám sát LAN từ Node 2</p>
            </div>
            <button onclick="exportHistoryCSV()" class="px-4 py-2 rounded-xl bg-ok/20 text-ok border border-ok/40 text-xs font-bold">
              ⬇ Xuất nhật ký CSV
            </button>
          </div>
          <div class="glass-card p-5">
            <div class="overflow-x-auto">
              <table>
                <thead class="text-txtsec border-b border-white/10 uppercase text-[11px]">
                  <tr>
                    <th class="py-3 px-3">Thời gian</th>
                    <th class="py-3 px-3">Sự kiện</th>
                    <th class="py-3 px-3">Chỉ số</th>
                    <th class="py-3 px-3">Mức độ</th>
                    <th class="py-3 px-3">Trạng thái</th>
                    <th class="py-3 px-3 text-right">Thao tác</th>
                  </tr>
                </thead>
                <tbody id="eventsTableBody"></tbody>
              </table>
            </div>
          </div>
        </section>
      </main>
    </div>
  </div>

  <script>
    const BASE_URL = window.location.protocol.startsWith('http') ? window.location.origin : 'http://192.168.4.1';

    const STATE = {
      currentView: 'dashboard',
      connected: false,
      buzzerOn: false,
      hr: 0,
      spo2: 0,
      isFall: false,
      hrMax: 120,
      spo2Min: 92,
      uptimeSec: 0,
      okCount: 0,
      fallCount: 0,
      alertCount: 0,
      hrSamples: [],
      events: [],
      notifications: [],
      webSound: true,
      nightMode: false
    };

    function escapeHtml(s) {
      return String(s ?? '').replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
    }

    const VIEW_TITLES = {
      dashboard: 'Trang chủ — Giám Sát Thời Gian Thực',
      monitoring3d: 'Giám Sát Tư Thế 3D — Node 1 & Node 2',
      system: 'Thiết Bị & Ngưỡng Cảnh Báo Cục Bộ',
      analytics: 'Nhật Ký Cảnh Báo & Té Ngã'
    };

    function switchView(viewId) {
      STATE.currentView = viewId;
      document.querySelectorAll('.view-section').forEach(el => el.classList.remove('active'));
      const target = document.getElementById('view-' + viewId);
      if (target) target.classList.add('active');
      document.querySelectorAll('.nav-item').forEach(item => item.classList.toggle('active', item.dataset.view === viewId));
      document.getElementById('headerPageTitle').textContent = VIEW_TITLES[viewId] || 'MedGuard IoT';
      toggleSidebar(false);
      if (viewId === 'monitoring3d') setTimeout(() => { initThreeJSIfNeeded(); resizeThreeJS(); }, 60);
    }

    function toggleSidebar(open) {
      document.getElementById('sidebar').classList.toggle('-translate-x-full', !open);
      document.getElementById('sidebarOverlay').classList.toggle('hidden', !open);
    }

    function applyNightMode(enabled) {
      STATE.nightMode = Boolean(enabled);
      document.body.classList.toggle('night-mode', STATE.nightMode);
    }

    function showToast(title, message, type = 'info') {
      const container = document.getElementById('toastContainer');
      const colors = {
        info: 'border-l-cyanmed bg-[#0D2038] text-white',
        ok: 'border-l-ok bg-[#0A2923] text-white',
        warn: 'border-l-warn bg-[#2E240B] text-white',
        danger: 'border-l-danger bg-[#3B0D18] text-white'
      };
      const el = document.createElement('div');
      el.className = 'pointer-events-auto p-4 rounded-xl border border-l-4 ' + (colors[type] || colors.info);
      el.innerHTML = '<div class="flex items-start justify-between gap-2"><div><p class="text-xs font-extrabold uppercase">' +
        escapeHtml(title) + '</p><p class="text-xs text-txtsec mt-1">' + escapeHtml(message) +
        '</p></div><button onclick="this.parentElement.parentElement.remove()" class="text-txtsec text-sm">&times;</button></div>';
      container.appendChild(el);
      setTimeout(() => el.remove(), 4500);
    }

    let sharedAudioCtx = null;
    function playAlertBeep(urgent = false) {
      if (!document.getElementById('toggleWebSound').checked) return;
      if (STATE.nightMode && !urgent) return;
      try {
        const AudioCtx = window.AudioContext || window.webkitAudioContext;
        if (!sharedAudioCtx) sharedAudioCtx = new AudioCtx();
        if (sharedAudioCtx.state === 'suspended') sharedAudioCtx.resume();
        const osc = sharedAudioCtx.createOscillator();
        const gain = sharedAudioCtx.createGain();
        osc.type = urgent ? 'sawtooth' : 'sine';
        osc.frequency.setValueAtTime(urgent ? 880 : 620, sharedAudioCtx.currentTime);
        gain.gain.setValueAtTime(0.08, sharedAudioCtx.currentTime);
        gain.gain.exponentialRampToValueAtTime(0.001, sharedAudioCtx.currentTime + (urgent ? 0.45 : 0.2));
        osc.connect(gain);
        gain.connect(sharedAudioCtx.destination);
        osc.start();
        osc.stop(sharedAudioCtx.currentTime + (urgent ? 0.45 : 0.2));
      } catch (e) {}
    }

    function formatUptime(sec) {
      const h = String(Math.floor(sec / 3600)).padStart(2, '0');
      const m = String(Math.floor((sec % 3600) / 60)).padStart(2, '0');
      const s = String(sec % 60).padStart(2, '0');
      return h + ':' + m + ':' + s;
    }

    function syncBuzzerUI(state) {
      STATE.buzzerOn = Boolean(state);
      const btn = document.getElementById('headerBuzzerBtn');
      const txt = document.getElementById('headerBuzzerText');
      const dashBuz = document.getElementById('dashBuzzerStateText');
      if (STATE.buzzerOn) {
        btn.className = 'flex items-center gap-2 px-3.5 py-2 rounded-xl text-xs font-bold bg-danger text-white border border-danger';
        txt.textContent = 'Còi tại chỗ: ĐANG BẬT';
        dashBuz.textContent = 'ĐANG BẬT';
        dashBuz.className = 'text-base font-bold text-danger';
      } else {
        btn.className = 'flex items-center gap-2 px-3.5 py-2 rounded-xl text-xs font-semibold bg-darkblue border border-danger/40 text-danger';
        txt.textContent = 'Còi tại chỗ: TẮT';
        dashBuz.textContent = 'TẮT';
        dashBuz.className = 'text-base font-bold text-ok';
      }
    }

    async function toggleBuzzer(forceState) {
      const targetState = typeof forceState === 'boolean' ? forceState : !STATE.buzzerOn;
      try {
        const res = await fetch(BASE_URL + '/buzzer?state=' + (targetState ? '1' : '0'), { cache: 'no-store' });
        if (res.ok) {
          const data = await res.json();
          syncBuzzerUI(data.buzzer);
          if (data.buzzer) playAlertBeep(true);
          showToast('Điều khiển còi Node 2', data.buzzer ? 'Đã BẬT còi báo động tại chỗ.' : 'Đã TẮT còi báo động tại chỗ.', data.buzzer ? 'danger' : 'ok');
        }
      } catch (e) {
        showToast('Lỗi kết nối Node 2', 'Không gửi được lệnh điều khiển còi.', 'warn');
      }
    }

    async function acknowledgeFall() {
      try {
        const res = await fetch(BASE_URL + '/ack', { cache: 'no-store' });
        if (res.ok) {
          const data = await res.json();
          STATE.isFall = false;
          syncBuzzerUI(data.buzzer);
          updateUI();
          showToast('Đã xác nhận an toàn', 'Đã xóa cờ té ngã và tắt còi báo động.', 'ok');
        }
      } catch (e) {}
    }

    function updateThresholdLabels() {
      document.getElementById('lblHrMax').textContent = document.getElementById('sliderHrMax').value + ' BPM';
      document.getElementById('lblSpo2Min').textContent = document.getElementById('sliderSpo2Min').value + ' %';
    }

    async function saveThresholdsToNode2() {
      const hrMax = document.getElementById('sliderHrMax').value;
      const spo2Min = document.getElementById('sliderSpo2Min').value;
      try {
        const res = await fetch(BASE_URL + '/thresholds?hrMax=' + hrMax + '&spo2Min=' + spo2Min, { cache: 'no-store' });
        if (res.ok) {
          STATE.hrMax = Number(hrMax);
          STATE.spo2Min = Number(spo2Min);
          updateUI();
          showToast('Đã đồng bộ ngưỡng', 'Node 2 đã áp dụng ngưỡng mới: HR Max ' + hrMax + ', SpO2 Min ' + spo2Min + '%.', 'ok');
        }
      } catch (e) {
        showToast('Lỗi đồng bộ', 'Không cập nhật được ngưỡng lên Node 2.', 'warn');
      }
    }

    async function pollNode2Sensors() {
      const badge = document.getElementById('node2StatusBadge');
      const dot = document.getElementById('node2StatusDot');
      const text = document.getElementById('node2StatusText');

      try {
        const ctrl = new AbortController();
        const t = setTimeout(() => ctrl.abort(), 1800);
        const res = await fetch(BASE_URL + '/sensors', { signal: ctrl.signal, cache: 'no-store' });
        clearTimeout(t);
        if (!res.ok) throw new Error('HTTP ' + res.status);
        const d = await res.json();

        if (!STATE.connected) {
          STATE.connected = true;
          badge.className = 'flex items-center gap-2 px-3.5 py-2 rounded-xl text-xs font-semibold border bg-ok/15 text-ok border-ok/40';
          dot.className = 'w-2.5 h-2.5 rounded-full bg-ok animate-pulse';
          text.textContent = 'Node 2 Online (LAN Thực Tế)';
        }

        const prevFall = STATE.isFall;
        STATE.hr = Number(d.hr || 0);
        STATE.spo2 = Number(d.spo2 || 0);
        STATE.isFall = Boolean(d.fall);
        STATE.hrMax = Number(d.hrMax || 120);
        STATE.spo2Min = Number(d.spo2Min || 92);
        STATE.uptimeSec = Number(d.uptimeSec || 0);

        if (d.apIp || d.staIp) {
          document.getElementById('sidebarIpInfo').textContent = (d.staIp && d.staIp !== '0.0.0.0')
            ? ('LAN: ' + d.staIp + ' | AP: ' + d.apIp)
            : ('AP: ' + d.apIp);
        }

        syncBuzzerUI(Boolean(d.buzzer));

        if (STATE.isFall && !prevFall) {
          STATE.fallCount++;
          STATE.alertCount++;
          const nowStr = new Date().toLocaleTimeString('vi-VN', { hour12: false });
          STATE.events.unshift({
            id: Date.now(), time: nowStr, type: 'Phát hiện té ngã',
            metric: Math.round(STATE.hr) + ' BPM / ' + Math.round(STATE.spo2) + '%',
            severity: 'Khẩn cấp', status: 'Chưa xử lý'
          });
          STATE.notifications.unshift({ id: Date.now(), title: 'PHÁT HIỆN TÉ NGÃ!', desc: 'Lúc ' + nowStr, read: false });
          renderEventsTable();
          renderNotifications();
          playAlertBeep(true);
          showToast('CẢNH BÁO TÉ NGÃ!', 'Node 1 phát hiện té ngã. Vui lòng kiểm tra ngay!', 'danger');
        } else if (!STATE.isFall) {
          STATE.okCount++;
        }

        if (STATE.hr > 0) {
          STATE.hrSamples.push(STATE.hr);
          if (STATE.hrSamples.length > 30) STATE.hrSamples.shift();
          pushDashChartPoint(STATE.hr);
        }

        updateUI();
      } catch (err) {
        if (STATE.connected) {
          STATE.connected = false;
          badge.className = 'flex items-center gap-2 px-3.5 py-2 rounded-xl text-xs font-semibold border bg-danger/15 text-danger border-danger/40';
          dot.className = 'w-2.5 h-2.5 rounded-full bg-danger';
          text.textContent = 'Mất kết nối tới Node 2';
        }
      }
    }

    function updateUI() {
      const timeStr = new Date().toLocaleTimeString('vi-VN', { hour12: false });
      document.getElementById('headerClock').textContent = timeStr + ' • Webserver cục bộ cổng 80 (' + (window.location.host || '192.168.4.1') + ')';
      document.getElementById('dashHrUpdated').textContent = timeStr;
      document.getElementById('devLastPacket').textContent = timeStr;
      document.getElementById('hud3dUpdated').textContent = 'Cập nhật: ' + timeStr;

      document.getElementById('dashBpmVal').textContent = Math.round(STATE.hr);
      document.getElementById('dashSpo2Val').textContent = Math.round(STATE.spo2) + '%';
      document.getElementById('dashSpo2Bar').style.width = Math.min(100, Math.max(0, STATE.spo2)) + '%';
      document.getElementById('dashHrRangeLabel').textContent = '50 – ' + STATE.hrMax + ' BPM';
      document.getElementById('statSpo2Thresh').textContent = STATE.spo2Min + '%';
      document.getElementById('statUptime').textContent = formatUptime(STATE.uptimeSec);

      document.getElementById('panel3dHr').innerHTML = Math.round(STATE.hr) + ' <span class="text-xs text-danger">BPM</span>';
      document.getElementById('panel3dSpo2').textContent = Math.round(STATE.spo2) + '%';

      const beatDuration = STATE.hr > 30 ? (60 / STATE.hr).toFixed(2) : 0.8;
      document.getElementById('heartSvgIcon').style.animationDuration = beatDuration + 's';

      const hrBadge = document.getElementById('dashHrStatusBadge');
      if (STATE.hr > STATE.hrMax) {
        hrBadge.textContent = 'Nhịp tim cao';
        hrBadge.className = 'px-3 py-1 rounded-full text-xs font-bold bg-danger/20 text-danger border border-danger/40';
      } else if (STATE.spo2 > 0 && STATE.spo2 < STATE.spo2Min) {
        hrBadge.textContent = 'SpO2 thấp';
        hrBadge.className = 'px-3 py-1 rounded-full text-xs font-bold bg-warn/20 text-warn border border-warn/40';
      } else {
        hrBadge.textContent = 'Bình thường';
        hrBadge.className = 'px-3 py-1 rounded-full text-xs font-bold bg-ok/20 text-ok border border-ok/40';
      }

      const fallCard = document.getElementById('dashFallCard');
      const banner = document.getElementById('dashMotionBanner');
      const iconWrap = document.getElementById('dashMotionIconWrap');
      const label = document.getElementById('dashMotionLabel');
      const sub = document.getElementById('dashMotionSub');
      const accelTxt = document.getElementById('dashAccelStatusText');
      const topFallBanner = document.getElementById('dashFallBanner');
      const hudDot = document.getElementById('hud3dDot');
      const hudStatus = document.getElementById('hud3dStatus');
      const panelMotion = document.getElementById('panel3dMotion');
      const hudFall = document.getElementById('hud3dFallAlert');

      if (STATE.isFall) {
        fallCard.classList.add('fall-alert-card');
        topFallBanner.classList.remove('hidden');
        banner.className = 'rounded-2xl p-4 bg-danger/20 border border-danger flex items-center justify-between gap-4 my-2';
        iconWrap.className = 'w-14 h-14 rounded-xl bg-danger text-white flex items-center justify-center shrink-0';
        iconWrap.innerHTML = '<span class="text-2xl font-bold">!</span>';
        label.textContent = 'PHÁT HIỆN TÉ NGÃ';
        label.className = 'text-2xl sm:text-3xl font-extrabold text-danger tracking-tight';
        sub.textContent = 'Tín hiệu té ngã từ Node 1! Còi báo động kích hoạt.';
        accelTxt.textContent = 'NGUY HIỂM';
        accelTxt.className = 'text-danger font-bold';

        hudDot.className = 'w-2.5 h-2.5 rounded-full bg-danger animate-pulse';
        hudStatus.textContent = 'PHÁT HIỆN TÉ NGÃ';
        hudStatus.className = 'text-base font-extrabold text-danger';
        panelMotion.textContent = 'PHÁT HIỆN TÉ NGÃ';
        panelMotion.className = 'text-base font-bold text-danger mt-0.5 block';
        hudFall.classList.remove('hidden');
      } else {
        fallCard.classList.remove('fall-alert-card');
        topFallBanner.classList.add('hidden');
        banner.className = 'rounded-2xl p-4 bg-ok/15 border border-ok/40 flex items-center justify-between gap-4 my-2';
        iconWrap.className = 'w-14 h-14 rounded-xl bg-ok/20 text-ok flex items-center justify-center shrink-0';
        iconWrap.innerHTML = '<span class="text-2xl font-bold">✓</span>';
        label.textContent = 'BÌNH THƯỜNG';
        label.className = 'text-2xl sm:text-3xl font-extrabold text-ok tracking-tight';
        sub.textContent = 'Tư thế ổn định • Chưa phát hiện té ngã';
        accelTxt.textContent = 'Ổn định';
        accelTxt.className = 'text-ok';

        hudDot.className = 'w-2.5 h-2.5 rounded-full bg-ok';
        hudStatus.textContent = 'BÌNH THƯỜNG';
        hudStatus.className = 'text-base font-extrabold text-ok';
        panelMotion.textContent = 'BÌNH THƯỜNG';
        panelMotion.className = 'text-base font-bold text-ok mt-0.5 block';
        hudFall.classList.add('hidden');
      }

      document.getElementById('statStationaryCount').textContent = STATE.okCount;
      document.getElementById('statFallCount').textContent = STATE.fallCount;
      document.getElementById('statAlertsToday').textContent = STATE.alertCount;
      if (STATE.hrSamples.length > 0) {
        const avg = STATE.hrSamples.reduce((a, b) => a + b, 0) / STATE.hrSamples.length;
        document.getElementById('statAvgHr').innerHTML = avg.toFixed(0) + ' <span class="text-xs font-normal text-txtsec">BPM</span>';
      }
    }

    // =========================================================================
    // ĐỒ THỊ ECG & GIA TỐC 60FPS (CANVAS THUẦN)
    // =========================================================================
    const ecgBuffer = new Array(240).fill(0);
    const accelBuffer = new Array(200).fill(0);
    let ecgPhase = 0, accelPhase = 0;

    function getECGSample(phase) {
      const p = phase % 1;
      if (p > 0.10 && p < 0.18) return Math.sin(((p - 0.10) / 0.08) * Math.PI) * 0.18;
      if (p >= 0.22 && p < 0.25) return -0.15;
      if (p >= 0.25 && p < 0.29) return Math.sin(((p - 0.25) / 0.04) * Math.PI) * 1.0;
      if (p >= 0.29 && p < 0.33) return -0.32;
      if (p > 0.42 && p < 0.58) return Math.sin(((p - 0.42) / 0.16) * Math.PI) * 0.28;
      return (Math.random() - 0.5) * 0.02;
    }

    function animateWaveCanvases() {
      const ecgCanvas = document.getElementById('ecgCanvas');
      if (ecgCanvas && ecgCanvas.offsetParent !== null) {
        const dpr = window.devicePixelRatio || 1;
        const w = ecgCanvas.clientWidth, h = ecgCanvas.clientHeight;
        if (ecgCanvas.width !== w * dpr || ecgCanvas.height !== h * dpr) { ecgCanvas.width = w * dpr; ecgCanvas.height = h * dpr; }
        const ctx = ecgCanvas.getContext('2d');
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);

        const bps = Math.max(0.6, (STATE.hr || 75) / 60);
        ecgPhase += bps / 60;
        ecgBuffer.push(getECGSample(ecgPhase));
        ecgBuffer.shift();

        ctx.clearRect(0, 0, w, h);
        ctx.strokeStyle = 'rgba(37, 217, 232, 0.08)';
        for (let x = 0; x < w; x += 24) { ctx.beginPath(); ctx.moveTo(x, 0); ctx.lineTo(x, h); ctx.stroke(); }
        for (let y = 0; y < h; y += 24) { ctx.beginPath(); ctx.moveTo(0, y); ctx.lineTo(w, y); ctx.stroke(); }

        ctx.beginPath();
        ctx.strokeStyle = '#20D99A';
        ctx.lineWidth = 2.2;
        const midY = h * 0.62, amp = h * 0.48;
        for (let i = 0; i < ecgBuffer.length; i++) {
          const x = (i / (ecgBuffer.length - 1)) * w;
          const y = midY - ecgBuffer[i] * amp;
          if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
        }
        ctx.stroke();
      }

      const acCanvas = document.getElementById('accelCanvas');
      if (acCanvas && acCanvas.offsetParent !== null) {
        const dpr = window.devicePixelRatio || 1;
        const w = acCanvas.clientWidth, h = acCanvas.clientHeight;
        if (acCanvas.width !== w * dpr || acCanvas.height !== h * dpr) { acCanvas.width = w * dpr; acCanvas.height = h * dpr; }
        const ctx = acCanvas.getContext('2d');
        ctx.setTransform(dpr, 0, 0, dpr, 0, 0);

        accelPhase += 0.14;
        const sample = STATE.isFall
          ? (Math.sin(accelPhase * 4.5) * 0.85 + (Math.random() - 0.5) * 0.35)
          : (Math.random() - 0.5) * 0.08;
        const color = STATE.isFall ? '#FF4D5A' : '#20D99A';
        accelBuffer.push(sample);
        accelBuffer.shift();

        ctx.clearRect(0, 0, w, h);
        ctx.strokeStyle = 'rgba(37, 217, 232, 0.08)';
        ctx.beginPath(); ctx.moveTo(0, h / 2); ctx.lineTo(w, h / 2); ctx.stroke();

        ctx.beginPath();
        ctx.strokeStyle = color;
        ctx.lineWidth = 2.2;
        for (let i = 0; i < accelBuffer.length; i++) {
          const x = (i / (accelBuffer.length - 1)) * w;
          const y = h / 2 - accelBuffer[i] * (h * 0.44);
          if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
        }
        ctx.stroke();
      }
      requestAnimationFrame(animateWaveCanvases);
    }

    // =========================================================================
    // MÔ HÌNH 3D (THREE.JS NẾU CÓ MẠNG + CANVAS 2D DỰ PHÒNG OFFLINE)
    // =========================================================================
    let threeInited = false, threeScene, threeCamera, threeRenderer;
    let mannequinRoot, accentMat, radarRing1;
    let autoRotate3D = true, camTheta = 0.35, camPhi = 1.25, camRadius = 4.6;
    let targetTheta = 0.35, targetPhi = 1.25, targetRadius = 4.6;
    let isDragging3D = false, prevMouse = { x: 0, y: 0 }, animClock3D = 0;

    function initThreeJSIfNeeded() {
      if (threeInited) return;
      const container = document.getElementById('threeContainer');
      if (!container) return;
      threeInited = true;

      if (typeof THREE === 'undefined') {
        const c = document.createElement('canvas');
        c.id = 'fallback3dCanvas';
        c.style.cssText = 'width:100%;height:100%;display:block;';
        container.appendChild(c);
        animateFallback2DMannequin();
        return;
      }

      threeScene = new THREE.Scene();
      threeScene.background = new THREE.Color(0x050E1B);
      const w = container.clientWidth || 800, h = container.clientHeight || 500;
      threeCamera = new THREE.PerspectiveCamera(42, w / h, 0.1, 100);
      threeRenderer = new THREE.WebGLRenderer({ antialias: true });
      threeRenderer.setSize(w, h);
      container.appendChild(threeRenderer.domElement);

      threeScene.add(new THREE.AmbientLight(0x88b4e6, 0.85));
      const dirLight = new THREE.DirectionalLight(0xffffff, 1.1);
      dirLight.position.set(3.5, 6.5, 4.5);
      threeScene.add(dirLight);
      threeScene.add(new THREE.GridHelper(12, 24, 0x25D9E8, 0x102A4C));

      radarRing1 = new THREE.Mesh(
        new THREE.RingGeometry(1.05, 1.12, 64),
        new THREE.MeshBasicMaterial({ color: 0x20D99A, side: THREE.DoubleSide, transparent: true, opacity: 0.75 })
      );
      radarRing1.rotation.x = -Math.PI / 2;
      radarRing1.position.y = 0.015;
      threeScene.add(radarRing1);

      const bodyMat = new THREE.MeshStandardMaterial({ color: 0xD8E6F5, roughness: 0.35 });
      accentMat = new THREE.MeshStandardMaterial({ color: 0x20D99A, emissive: 0x20D99A, emissiveIntensity: 0.55 });

      mannequinRoot = new THREE.Group();
      mannequinRoot.position.y = 1.02;
      threeScene.add(mannequinRoot);

      const torso = new THREE.Mesh(new THREE.CylinderGeometry(0.20, 0.14, 0.65, 16), bodyMat);
      torso.position.y = 0.25;
      mannequinRoot.add(torso);
      const head = new THREE.Mesh(new THREE.SphereGeometry(0.14, 20, 20), bodyMat);
      head.position.y = 0.72;
      mannequinRoot.add(head);

      [-1, 1].forEach(s => {
        const arm = new THREE.Mesh(new THREE.CylinderGeometry(0.045, 0.036, 0.56, 12), bodyMat);
        arm.position.set(s * 0.26, 0.22, 0);
        mannequinRoot.add(arm);
        const leg = new THREE.Mesh(new THREE.CylinderGeometry(0.06, 0.042, 0.86, 12), bodyMat);
        leg.position.set(s * 0.11, -0.45, 0);
        mannequinRoot.add(leg);
      });

      const dom = threeRenderer.domElement;
      dom.addEventListener('mousedown', e => { isDragging3D = true; autoRotate3D = false; updateAutoRotateBtn(); prevMouse = { x: e.clientX, y: e.clientY }; });
      window.addEventListener('mouseup', () => { isDragging3D = false; });
      window.addEventListener('mousemove', e => {
        if (!isDragging3D) return;
        targetTheta -= (e.clientX - prevMouse.x) * 0.008;
        targetPhi = Math.max(0.25, Math.min(1.48, targetPhi - (e.clientY - prevMouse.y) * 0.006));
        prevMouse = { x: e.clientX, y: e.clientY };
      });
      animateThreeJS();
    }

    function lerp(a, b, t) { return a + (b - a) * t; }

    function animateThreeJS() {
      requestAnimationFrame(animateThreeJS);
      if (!threeRenderer || STATE.currentView !== 'monitoring3d') return;
      animClock3D += 0.016;
      const targetHex = STATE.isFall ? 0xFF4D5A : 0x20D99A;
      accentMat.color.lerp(new THREE.Color(targetHex), 0.1);
      radarRing1.material.color.lerp(new THREE.Color(targetHex), 0.1);

      if (STATE.isFall) {
        mannequinRoot.position.y = lerp(mannequinRoot.position.y, 0.18, 0.08);
        mannequinRoot.rotation.x = lerp(mannequinRoot.rotation.x, -Math.PI / 2 + 0.08, 0.08);
      } else {
        mannequinRoot.position.y = lerp(mannequinRoot.position.y, 1.02 + Math.sin(animClock3D * 2) * 0.01, 0.08);
        mannequinRoot.rotation.x = lerp(mannequinRoot.rotation.x, 0, 0.08);
      }

      if (autoRotate3D) targetTheta += 0.005;
      camTheta = lerp(camTheta, targetTheta, 0.1);
      camPhi = lerp(camPhi, targetPhi, 0.1);
      camRadius = lerp(camRadius, targetRadius, 0.1);
      threeCamera.position.x = camRadius * Math.sin(camPhi) * Math.sin(camTheta);
      threeCamera.position.y = camRadius * Math.cos(camPhi) + 0.85;
      threeCamera.position.z = camRadius * Math.sin(camPhi) * Math.cos(camTheta);
      threeCamera.lookAt(0, STATE.isFall ? 0.35 : 0.95, 0);
      document.getElementById('hud3dAngle').textContent = Math.round(((camTheta * 180 / Math.PI) % 360 + 360) % 360) + '°';
      threeRenderer.render(threeScene, threeCamera);
    }

    function animateFallback2DMannequin() {
      requestAnimationFrame(animateFallback2DMannequin);
      const c = document.getElementById('fallback3dCanvas');
      if (!c || STATE.currentView !== 'monitoring3d') return;
      const w = c.clientWidth, h = c.clientHeight;
      if (c.width !== w || c.height !== h) { c.width = w; c.height = h; }
      const ctx = c.getContext('2d');
      ctx.clearRect(0, 0, w, h);

      const color = STATE.isFall ? '#FF4D5A' : '#20D99A';
      const cx = w / 2, cy = h * 0.68;
      ctx.strokeStyle = 'rgba(37, 217, 232, 0.25)';
      ctx.beginPath(); ctx.ellipse(cx, cy + 55, 130, 32, 0, 0, Math.PI * 2); ctx.stroke();

      ctx.save();
      ctx.translate(cx, cy);
      if (STATE.isFall) { ctx.translate(0, 35); ctx.rotate(-Math.PI / 2.1); }
      ctx.strokeStyle = '#D8E6F5'; ctx.lineWidth = 10; ctx.lineCap = 'round';
      ctx.beginPath(); ctx.moveTo(0, -10); ctx.lineTo(0, -95); ctx.stroke();
      ctx.fillStyle = '#D8E6F5'; ctx.beginPath(); ctx.arc(0, -122, 20, 0, Math.PI * 2); ctx.fill();
      ctx.beginPath(); ctx.moveTo(0, -85); ctx.lineTo(-28, -35); ctx.stroke();
      ctx.beginPath(); ctx.moveTo(0, -85); ctx.lineTo(28, -35); ctx.stroke();
      ctx.beginPath(); ctx.moveTo(0, -10); ctx.lineTo(-20, 52); ctx.stroke();
      ctx.beginPath(); ctx.moveTo(0, -10); ctx.lineTo(20, 52); ctx.stroke();
      ctx.fillStyle = color;
      [[0,-85],[0,-10],[-20,52],[20,52]].forEach(([jx,jy]) => { ctx.beginPath(); ctx.arc(jx, jy, 6, 0, Math.PI * 2); ctx.fill(); });
      ctx.restore();
    }

    function resizeThreeJS() {
      if (!threeRenderer || !threeCamera) return;
      const c = document.getElementById('threeContainer');
      if (c.clientWidth > 0 && c.clientHeight > 0) {
        threeCamera.aspect = c.clientWidth / c.clientHeight;
        threeCamera.updateProjectionMatrix();
        threeRenderer.setSize(c.clientWidth, c.clientHeight);
      }
    }

    function toggleAutoRotate3D() { autoRotate3D = !autoRotate3D; updateAutoRotateBtn(); }
    function updateAutoRotateBtn() {
      const btn = document.getElementById('btnAutoRotate3d');
      btn.textContent = autoRotate3D ? 'Tự xoay 360°: BẬT' : 'Tự xoay 360°: TẮT';
      btn.className = autoRotate3D ? 'px-3 py-1.5 rounded-lg text-xs font-semibold bg-electric text-white' : 'px-3 py-1.5 rounded-lg text-xs font-semibold bg-white/10 text-txtsec';
    }
    function setCameraPreset(p) {
      autoRotate3D = false; updateAutoRotateBtn();
      if (p === 'front') { targetTheta = 0; targetPhi = 1.32; targetRadius = 4.4; }
      if (p === 'side')  { targetTheta = Math.PI / 2; targetPhi = 1.28; targetRadius = 4.5; }
      if (p === 'reset') { targetTheta = 0.35; targetPhi = 1.25; targetRadius = 4.6; autoRotate3D = true; updateAutoRotateBtn(); }
    }

    // =========================================================================
    // BIỂU ĐỒ NHỊP TIM (CHART.JS HOẶC CANVAS 2D OFFLINE)
    // =========================================================================
    let dashChart = null;
    const hrHistoryPoints = [];

    function initDashOverviewChart() {
      const canvas = document.getElementById('dashOverviewChart');
      if (typeof Chart !== 'undefined') {
        dashChart = new Chart(canvas.getContext('2d'), {
          type: 'line',
          data: {
            labels: [],
            datasets: [{
              label: 'Nhịp tim (BPM)', data: [],
              borderColor: '#25D9E8', backgroundColor: 'rgba(37, 217, 232, 0.2)',
              borderWidth: 2.5, fill: true, tension: 0.4
            }]
          },
          options: {
            responsive: true, maintainAspectRatio: false,
            plugins: { legend: { labels: { color: '#F5F8FF' } } },
            scales: {
              x: { ticks: { color: '#AAB9CC' }, grid: { color: 'rgba(255,255,255,0.06)' } },
              y: { min: 45, max: 145, ticks: { color: '#AAB9CC' }, grid: { color: 'rgba(255,255,255,0.06)' } }
            }
          }
        });
      }
    }

    function pushDashChartPoint(hr) {
      const nowLabel = new Date().toLocaleTimeString('vi-VN', { hour: '2-digit', minute: '2-digit', second: '2-digit' });
      hrHistoryPoints.push({ t: nowLabel, v: Math.round(hr) });
      if (hrHistoryPoints.length > 20) hrHistoryPoints.shift();

      if (dashChart) {
        dashChart.data.labels = hrHistoryPoints.map(p => p.t);
        dashChart.data.datasets[0].data = hrHistoryPoints.map(p => p.v);
        dashChart.update('none');
      } else {
        const c = document.getElementById('dashOverviewChart');
        if (!c) return;
        const w = c.clientWidth || 600, h = c.clientHeight || 240;
        c.width = w; c.height = h;
        const ctx = c.getContext('2d');
        ctx.clearRect(0, 0, w, h);
        const pad = 34;
        ctx.strokeStyle = 'rgba(255,255,255,0.08)'; ctx.fillStyle = '#AAB9CC'; ctx.font = '11px sans-serif';
        [50, 80, 110, 140].forEach(val => {
          const y = h - pad - ((val - 45) / 100) * (h - pad * 1.6);
          ctx.beginPath(); ctx.moveTo(pad, y); ctx.lineTo(w - 12, y); ctx.stroke();
          ctx.fillText(val, 4, y + 4);
        });
        if (hrHistoryPoints.length < 2) return;
        ctx.beginPath(); ctx.strokeStyle = '#25D9E8'; ctx.lineWidth = 2.5;
        hrHistoryPoints.forEach((pt, idx) => {
          const x = pad + (idx / (hrHistoryPoints.length - 1)) * (w - pad - 16);
          const y = h - pad - ((pt.v - 45) / 100) * (h - pad * 1.6);
          if (idx === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y);
        });
        ctx.stroke();
      }
    }

    function renderEventsTable() {
      const tbody = document.getElementById('eventsTableBody');
      if (!STATE.events.length) {
        tbody.innerHTML = '<tr><td colspan="6" class="py-4 px-3 text-center text-xs text-txtsec">Chưa ghi nhận sự cố té ngã nào trong phiên hiện tại.</td></tr>';
        return;
      }
      tbody.innerHTML = STATE.events.map(ev =>
        '<tr>' +
          '<td class="py-3 px-3 text-txtsec">' + escapeHtml(ev.time) + '</td>' +
          '<td class="py-3 px-3 text-white">' + escapeHtml(ev.type) + '</td>' +
          '<td class="py-3 px-3 text-cyanmed font-mono text-xs">' + escapeHtml(ev.metric) + '</td>' +
          '<td class="py-3 px-3"><span class="px-2.5 py-1 rounded-full text-[11px] font-bold bg-danger/20 text-danger">' + escapeHtml(ev.severity) + '</span></td>' +
          '<td class="py-3 px-3 text-danger font-bold">' + escapeHtml(ev.status) + '</td>' +
          '<td class="py-3 px-3 text-right"><button onclick="resolveEvent(' + ev.id + ')" class="px-3 py-1 rounded-lg bg-ok/20 text-ok text-xs font-bold">Xác nhận</button></td>' +
        '</tr>'
      ).join('');
    }

    function resolveEvent(id) {
      const ev = STATE.events.find(e => e.id === id);
      if (ev) ev.status = 'Đã xử lý';
      renderEventsTable();
    }

    function exportHistoryCSV() {
      const header = ['Thời gian', 'Sự kiện', 'Chỉ số', 'Mức độ', 'Trạng thái'];
      const rows = STATE.events.map(e => [e.time, e.type, e.metric, e.severity, e.status]);
      const csv = '\uFEFF' + [header, ...rows].map(r => r.join(',')).join('\n');
      const a = document.createElement('a');
      a.href = URL.createObjectURL(new Blob([csv], { type: 'text/csv;charset=utf-8;' }));
      a.download = 'MedGuard_Node2_Log.csv';
      a.click();
    }

    function toggleNotificationDropdown() { document.getElementById('notifDropdown').classList.toggle('hidden'); }
    document.addEventListener('click', e => {
      const w = document.getElementById('notifWrapper');
      if (w && !w.contains(e.target)) document.getElementById('notifDropdown').classList.add('hidden');
    });

    function renderNotifications() {
      const unread = STATE.notifications.filter(n => !n.read).length;
      const badge = document.getElementById('notifUnreadBadge');
      badge.textContent = unread;
      badge.classList.toggle('hidden', unread === 0);
      document.getElementById('notifList').innerHTML = STATE.notifications.length
        ? STATE.notifications.map(n =>
            '<div class="p-2.5 rounded-xl border bg-danger/15 border-danger/40"><p class="text-xs font-bold text-white">' +
            escapeHtml(n.title) + '</p><p class="text-[11px] text-txtsec">' + escapeHtml(n.desc) + '</p></div>').join('')
        : '<p class="text-xs text-txtsec">Chưa có cảnh báo mới.</p>';
    }

    function markAllNotifsRead() { STATE.notifications.forEach(n => n.read = true); renderNotifications(); }

    window.onload = function () {
      document.getElementById('devCurrentHost').textContent = window.location.host || '192.168.4.1';
      renderEventsTable();
      renderNotifications();
      initDashOverviewChart();
      animateWaveCanvases();
      pollNode2Sensors();
      setInterval(pollNode2Sensors, 1000);
    };
  </script>
</body>
</html>
)rawliteral";

// =========================================================================
// ĐĂNG KÝ CÁC ROUTE API CỔNG 80 & ĐỒNG BỘ BIẾN GLOBAL
// =========================================================================
static void setup_http_routes() {
    // 1. Trang chủ giao diện cục bộ (đọc từ Flash PROGMEM)
    server.on("/", HTTP_GET, []() {
        server.sendHeader("Cache-Control", "no-cache, no-store, must-revalidate");
        server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
    });

    // 2. API trả chỉ số sinh tồn từ Node 1 -> Node 2 theo thời gian thực
    server.on("/sensors", HTTP_GET, []() {
        server.sendHeader("Access-Control-Allow-Origin", "*");
        String json = "{";
        json += "\"hr\":" + String(glob_hr, 1) + ",";
        json += "\"spo2\":" + String(glob_spo2, 1) + ",";
        json += "\"fall\":" + String(glob_is_fall ? "true" : "false") + ",";
        json += "\"buzzer\":" + String(isBuzzerOn() ? "true" : "false") + ",";
        json += "\"hrMax\":" + String(glob_hr_max_threshold, 0) + ",";
        json += "\"spo2Min\":" + String(glob_spo2_min_threshold, 0) + ",";
        json += "\"apIp\":\"" + WiFi.softAPIP().toString() + "\",";
        json += "\"staIp\":\"" + WiFi.localIP().toString() + "\",";
        json += "\"uptimeSec\":" + String(millis() / 1000);
        json += "}";
        server.send(200, "application/json", json);
    });

    // 3. API chủ động BẬT / TẮT còi báo động tại chỗ (?state=1 hoặc ?state=0)
    server.on("/buzzer", HTTP_GET, []() {
        server.sendHeader("Access-Control-Allow-Origin", "*");
        bool targetState = !isBuzzerOn();
        if (server.hasArg("state")) {
            targetState = (server.arg("state") == "1" || server.arg("state") == "true");
        }

        // setManualBuzzer(false) tự đặt cờ muted để task_local_alert không bật lại còi
        setManualBuzzer(targetState);

        String json = "{\"buzzer\":" + String(isBuzzerOn() ? "true" : "false") + "}";
        server.send(200, "application/json", json);
    });

    // 4. API xác nhận an toàn (xóa cờ té ngã + tắt còi)
    server.on("/ack", HTTP_GET, []() {
        server.sendHeader("Access-Control-Allow-Origin", "*");
        portENTER_CRITICAL(&glob_alert_mux);
        glob_is_fall = false;
        portEXIT_CRITICAL(&glob_alert_mux);
        setManualBuzzer(false);
        server.send(200, "application/json", "{\"ok\":true,\"buzzer\":false}");
    });

    // 5. API cập nhật ngưỡng cảnh báo trực tiếp từ Web cục bộ
    server.on("/thresholds", HTTP_GET, []() {
        server.sendHeader("Access-Control-Allow-Origin", "*");
        if (server.hasArg("hrMax")) {
            glob_hr_max_threshold = server.arg("hrMax").toFloat();
        }
        if (server.hasArg("spo2Min")) {
            glob_spo2_min_threshold = server.arg("spo2Min").toFloat();
        }
        server.send(200, "application/json", "{\"ok\":true}");
    });

    // 6. Cài đặt WiFi router (lưu NVS khi kết nối thành công)
    server.on("/settings", HTTP_GET, []() {
        server.send(200, "text/html; charset=utf-8",
            "<!DOCTYPE html><html><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
            "<title>Wi-Fi Setup</title></head><body style=\"font-family:Arial;text-align:center;padding:30px\">"
            "<h2>Cấu hình Wi-Fi Router</h2><form action=\"/connect\" method=\"get\">"
            "<input name=\"ssid\" placeholder=\"Tên Wi-Fi (2.4GHz)\" required style=\"padding:10px;width:80%;margin:5px\"><br>"
            "<input name=\"pass\" type=\"password\" placeholder=\"Mật khẩu Wi-Fi\" style=\"padding:10px;width:80%;margin:5px\"><br>"
            "<button type=\"submit\" style=\"padding:10px 30px\">Kết nối</button></form></body></html>");
    });
    server.on("/connect", HTTP_GET, []() {
        wifi_ssid = server.arg("ssid");
        wifi_password = server.arg("pass");
        server.send(200, "text/plain; charset=utf-8", "Dang ket noi " + wifi_ssid + "...");
        WiFi.begin(wifi_ssid.c_str(), wifi_password.c_str());
        wifi_connecting = true;
        wifi_connect_start_ms = millis();
    });

    server.onNotFound([]() {
        server.sendHeader("Location", "/");
        server.send(302, "text/plain", "");
    });
}

// =========================================================================
// FREERTOS TASK CHÍNH CỦA WEBSERVER CỔNG 80
// =========================================================================
void main_server_task(void *pvParameters) {
    // Khởi tạo điểm phát Wi-Fi cục bộ dự phòng (192.168.4.1)
    WiFi.softAP(ap_ssid.c_str(), ap_password.c_str(), esp_now_channel);
    Serial.print("[WebServer] SoftAP IP: http://");
    Serial.println(WiFi.softAPIP());

    // Tự nối lại WiFi đã lưu trong NVS
    {
        Preferences prefs;
        prefs.begin("wifi", true);
        wifi_ssid = prefs.getString("ssid", "");
        wifi_password = prefs.getString("pass", "");
        prefs.end();
        if (wifi_ssid.length() > 0) {
            Serial.printf("[WiFi] Dung WiFi da luu: %s\n", wifi_ssid.c_str());
            WiFi.begin(wifi_ssid.c_str(), wifi_password.c_str());
            wifi_connecting = true;
            wifi_connect_start_ms = millis();
        }
    }

    setup_http_routes();
    server.begin();
    Serial.println("[WebServer] Da khoi dong Webserver cuc bo tai cong 80.");

    bool internetSemaphoreGiven = false;

    while (1) {
        server.handleClient();

        // Báo cho task_cloud_coreiot biết khi Wi-Fi STA đã nối thành công vào Router
        if (WiFi.status() == WL_CONNECTED) {
            if (wifi_connecting) {
                Preferences prefs;
                prefs.begin("wifi", false);
                prefs.putString("ssid", wifi_ssid);
                prefs.putString("pass", wifi_password);
                prefs.end();
                Serial.printf("[WiFi] Router channel: %d\n", WiFi.channel());
                wifi_connecting = false;
            }
            isWifiConnected = true;
            if (!internetSemaphoreGiven) {
                Serial.print("[WebServer] LAN IP: http://");
                Serial.println(WiFi.localIP());
                if (xBinarySemaphoreInternet != NULL) {
                    xSemaphoreGive(xBinarySemaphoreInternet);
                }
                internetSemaphoreGiven = true;
            }
        } else {
            isWifiConnected = false;
            internetSemaphoreGiven = false;
            if (wifi_connecting && millis() - wifi_connect_start_ms > 10000) {
                Serial.println("[WiFi] Ket noi that bai.");
                wifi_connecting = false;
            }
        }

        // Nhường CPU 10ms cho các task khác (OLED_Buzz, CoreIoT) mà vẫn phản hồi HTTP tức thì
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}