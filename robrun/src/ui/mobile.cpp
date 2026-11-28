#include "ui/mobile.hpp"

#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "core/settings.hpp"

// Minimal embedded HTTP server: serves a touch-friendly control page and a
// tiny JSON API so the user can toggle features from their phone on the LAN.

namespace rr {
namespace {

// ---- embedded HTML ---------------------------------------------------------
// Compact single-page app that polls /api/state and posts toggle requests.
static const char* kHtml = R"html(<!DOCTYPE html>
<html><head><meta name=viewport content="width=device-width,initial-scale=1">
<title>RobRun</title><style>
*{box-sizing:border-box;margin:0;padding:0}
body{background:#0d0b1a;color:#e8e0ff;font-family:sans-serif;padding:16px;max-width:400px;margin:auto}
h2{color:#a855f7;margin:0 0 20px;font-size:22px}
.btn{display:block;width:100%;padding:16px 12px;margin:10px 0;border:none;border-radius:10px;
  font-size:17px;font-weight:600;cursor:pointer;letter-spacing:.5px;transition:background .15s}
.on{background:#7c3aed;color:#fff}.off{background:#1e1a30;color:#8870c0}
.row{display:flex;gap:8px}.row .btn{flex:1}
#status{margin-top:18px;padding:10px;background:#13102a;border-radius:8px;
  font-size:12px;color:#665580;text-align:center}
</style></head><body>
<h2>&#9679; RobRun Remote</h2>
<button class=btn id=esp_btn onclick=tog('esp')>ESP</button>
<button class=btn id=aim_btn onclick=tog('aim')>Aimbot</button>
<div class=row>
  <button class=btn id=noclip_btn onclick=tog('noclip')>Noclip</button>
  <button class=btn id=freecam_btn onclick=tog('freecam')>Freecam</button>
</div>
<div id=status>connecting&hellip;</div>
<script>
async function poll(){
  try{
    const r=await fetch('/api/state');const d=await r.json();
    upd('esp_btn',d.esp,'ESP');upd('aim_btn',d.aim,'Aimbot');
    upd('noclip_btn',d.noclip,'Noclip');upd('freecam_btn',d.freecam,'Freecam');
    document.getElementById('status').textContent=
      'fps: '+d.fps.toFixed(0)+'  entities: '+d.ents+'  connected';
  }catch(e){document.getElementById('status').textContent='disconnected';}
}
function upd(id,val,name){
  const b=document.getElementById(id);
  b.textContent=name+(val?' ON':' OFF');
  b.className='btn '+(val?'on':'off');
}
async function tog(k){
  try{await fetch('/api/toggle/'+k,{method:'POST'});}catch(e){}
  poll();
}
setInterval(poll,900);poll();
</script></body></html>)html";

// ---- minimal HTTP parser ---------------------------------------------------

struct Request {
    char method[8];
    char path[128];
};

static bool ParseRequest(const char* buf, int len, Request& req) {
    // e.g. "GET /api/state HTTP/1.1\r\n..."
    int i = 0;
    int m = 0;
    while (i < len && m < 7 && buf[i] != ' ') req.method[m++] = buf[i++];
    req.method[m] = '\0';
    if (i >= len || buf[i] != ' ') return false;
    ++i;
    int p = 0;
    while (i < len && p < 127 && buf[i] != ' ' && buf[i] != '\r') req.path[p++] = buf[i++];
    req.path[p] = '\0';
    return m > 0 && p > 0;
}

// ---- response builders -----------------------------------------------------

static std::string MakeResponse(int code, const char* mime, const char* body, std::size_t body_len) {
    char header[256];
    int hlen = std::snprintf(header, sizeof(header),
        "HTTP/1.0 %d OK\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
        "Access-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n",
        code, mime, body_len);
    std::string resp(header, static_cast<std::size_t>(hlen));
    resp.append(body, body_len);
    return resp;
}

static std::string StateJson(MobileStatus* st) {
    char buf[256];
    std::snprintf(buf, sizeof(buf),
        "{\"esp\":%s,\"aim\":%s,\"noclip\":%s,\"freecam\":%s,"
        "\"fps\":%.1f,\"ents\":%d}",
        st->esp_enabled.load() ? "true" : "false",
        st->aim_enabled.load() ? "true" : "false",
        st->noclip_enabled.load() ? "true" : "false",
        st->freecam_enabled.load() ? "true" : "false",
        static_cast<double>(st->fps.load()),
        st->ent_count.load());
    return std::string(buf);
}

// ---- server thread ---------------------------------------------------------

void MobileServer::ThreadFunc(MobileServer* self, MobileStatus* status, int port) {
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        self->running_.store(false);
        return;
    }

    SOCKET srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (srv == INVALID_SOCKET) {
        WSACleanup();
        self->running_.store(false);
        return;
    }

    const int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR,
               reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(static_cast<u_short>(port));

    if (bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
        listen(srv, 4) != 0) {
        closesocket(srv);
        WSACleanup();
        self->running_.store(false);
        return;
    }

    // non-blocking accept so we can check stop_requested_
    u_long nonblock = 1;
    ioctlsocket(srv, FIONBIO, &nonblock);

    self->running_.store(true);

    while (!self->stop_requested_.load()) {
        sockaddr_in client{};
        int clen = sizeof(client);
        SOCKET conn = accept(srv, reinterpret_cast<sockaddr*>(&client), &clen);
        if (conn == INVALID_SOCKET) {
            Sleep(10);
            continue;
        }

        // read request
        char buf[2048];
        int received = recv(conn, buf, sizeof(buf) - 1, 0);
        if (received <= 0) {
            closesocket(conn);
            continue;
        }
        buf[received] = '\0';

        Request req{};
        std::string resp;
        if (!ParseRequest(buf, received, req)) {
            closesocket(conn);
            continue;
        }

        if (std::strcmp(req.method, "GET") == 0 && std::strcmp(req.path, "/") == 0) {
            resp = MakeResponse(200, "text/html", kHtml, std::strlen(kHtml));
        } else if (std::strcmp(req.method, "GET") == 0 &&
                   std::strcmp(req.path, "/api/state") == 0) {
            const std::string json = StateJson(status);
            resp = MakeResponse(200, "application/json", json.c_str(), json.size());
        } else if (std::strcmp(req.method, "POST") == 0 &&
                   std::strcmp(req.path, "/api/toggle/esp") == 0) {
            status->toggle_esp.store(true);
            resp = MakeResponse(200, "application/json", "{\"ok\":true}", 10);
        } else if (std::strcmp(req.method, "POST") == 0 &&
                   std::strcmp(req.path, "/api/toggle/aim") == 0) {
            status->toggle_aim.store(true);
            resp = MakeResponse(200, "application/json", "{\"ok\":true}", 10);
        } else if (std::strcmp(req.method, "POST") == 0 &&
                   std::strcmp(req.path, "/api/toggle/noclip") == 0) {
            status->toggle_noclip.store(true);
            resp = MakeResponse(200, "application/json", "{\"ok\":true}", 10);
        } else if (std::strcmp(req.method, "POST") == 0 &&
                   std::strcmp(req.path, "/api/toggle/freecam") == 0) {
            status->toggle_freecam.store(true);
            resp = MakeResponse(200, "application/json", "{\"ok\":true}", 10);
        } else {
            const char* not_found = "Not Found";
            resp = MakeResponse(404, "text/plain", not_found, 9);
        }

        send(conn, resp.c_str(), static_cast<int>(resp.size()), 0);
        closesocket(conn);
    }

    closesocket(srv);
    WSACleanup();
    self->running_.store(false);
}

}  // namespace

bool MobileServer::Start(int port, MobileStatus& status, std::string& error) {
    if (running_.load()) {
        return true;
    }
    stop_requested_.store(false);

    // Build local LAN URL hint (best-effort; just shows the port)
    char hostname[128] = {};
    if (gethostname(hostname, sizeof(hostname)) == 0) {
        char port_str[8];
        std::snprintf(port_str, sizeof(port_str), "%d", port);
        url_ = "http://" + std::string(hostname) + ":" + port_str + "/";
    } else {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "http://YOUR_PC_IP:%d/", port);
        url_ = buf;
    }

    thread_ = std::thread(&MobileServer::ThreadFunc, this, &status, port);

    // Brief wait for the socket to bind before we return success
    for (int i = 0; i < 20 && !running_.load(); ++i) {
        Sleep(10);
    }
    if (!running_.load()) {
        stop_requested_.store(true);
        if (thread_.joinable()) thread_.join();
        error = "mobile server failed to bind on port " + std::to_string(port);
        return false;
    }
    return true;
}

void MobileServer::Stop() {
    if (!running_.load()) {
        return;
    }
    stop_requested_.store(true);
    if (thread_.joinable()) {
        thread_.join();
    }
}

void ApplyMobileToggles(Settings& settings, MobileStatus& status) {
    if (status.toggle_esp.exchange(false)) {
        settings.esp.enabled = !settings.esp.enabled;
    }
    if (status.toggle_aim.exchange(false)) {
        settings.aim.enabled = !settings.aim.enabled;
    }
    if (status.toggle_noclip.exchange(false)) {
        settings.move.noclip = !settings.move.noclip;
    }
    if (status.toggle_freecam.exchange(false)) {
        settings.camera.freecam.enabled = !settings.camera.freecam.enabled;
    }
}

void UpdateMobileStatus(const Settings& settings, MobileStatus& status,
                        float fps, int ent_count) {
    status.esp_enabled.store(settings.esp.enabled);
    status.aim_enabled.store(settings.aim.enabled);
    status.noclip_enabled.store(settings.move.noclip);
    status.freecam_enabled.store(settings.camera.freecam.enabled);
    status.fps.store(fps);
    status.ent_count.store(ent_count);
}

}  // namespace rr
