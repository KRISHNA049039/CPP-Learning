#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <psapi.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

// ============================================================================
// RAII Wrappers for Winsock2
// ============================================================================
class WinsockGuard {
public:
    WinsockGuard() {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            throw std::runtime_error("WSAStartup failed");
        }
    }
    ~WinsockGuard() { WSACleanup(); }
    WinsockGuard(const WinsockGuard&) = delete;
    WinsockGuard& operator=(const WinsockGuard&) = delete;
};

class TcpSocket {
public:
    explicit TcpSocket(SOCKET s = INVALID_SOCKET) : sock_(s) {}
    ~TcpSocket() { close(); }

    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;

    TcpSocket(TcpSocket&& other) noexcept : sock_(other.sock_) {
        other.sock_ = INVALID_SOCKET;
    }
    TcpSocket& operator=(TcpSocket&& other) noexcept {
        if (this != &other) {
            close();
            sock_ = other.sock_;
            other.sock_ = INVALID_SOCKET;
        }
        return *this;
    }

    SOCKET get() const { return sock_; }
    bool valid() const { return sock_ != INVALID_SOCKET; }

    void close() {
        if (sock_ != INVALID_SOCKET) {
            closesocket(sock_);
            sock_ = INVALID_SOCKET;
        }
    }

private:
    SOCKET sock_;
};

static bool send_all(SOCKET s, const std::string& data) {
    std::size_t sent_total = 0;
    while (sent_total < data.size()) {
        int n = send(s, data.data() + sent_total,
                     static_cast<int>(data.size() - sent_total), 0);
        if (n <= 0) return false;
        sent_total += static_cast<std::size_t>(n);
    }
    return true;
}

// ============================================================================
// Global Server State & Live System Metrics Sampler
// ============================================================================
static std::atomic<bool> g_running{true};
static std::atomic<int> g_sse_clients{0};
static std::atomic<uint64_t> g_total_requests{0};
static std::atomic<SOCKET> g_listen_sock{INVALID_SOCKET};

static uint64_t ft_u64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

struct Metrics {
    double sys_cpu = 0.0;
    double ram_mb = 0.0;
    int sse_clients = 0;
    uint64_t total_requests = 0;
    uint64_t uptime_sec = 0;
};

class MetricsSampler {
public:
    MetricsSampler() : start_(std::chrono::steady_clock::now()) {
        FILETIME idle{}, kernel{}, user{};
        GetSystemTimes(&idle, &kernel, &user);
        prev_idle_ = ft_u64(idle);
        prev_total_ = ft_u64(kernel) + ft_u64(user);
    }

    Metrics sample() {
        std::lock_guard<std::mutex> lock(mu_);
        FILETIME idle{}, kernel{}, user{};
        GetSystemTimes(&idle, &kernel, &user);
        uint64_t cur_idle = ft_u64(idle);
        uint64_t cur_total = ft_u64(kernel) + ft_u64(user);
        uint64_t d_idle = cur_idle - prev_idle_;
        uint64_t d_total = cur_total - prev_total_;
        if (d_total > 0) {
            last_cpu_ = 100.0 * (1.0 - static_cast<double>(d_idle) / static_cast<double>(d_total));
            prev_idle_ = cur_idle;
            prev_total_ = cur_total;
        }

        PROCESS_MEMORY_COUNTERS pmc{};
        pmc.cb = sizeof(pmc);
        GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc));

        Metrics m;
        m.sys_cpu = last_cpu_;
        m.ram_mb = pmc.WorkingSetSize / (1024.0 * 1024.0);
        m.sse_clients = g_sse_clients.load();
        m.total_requests = g_total_requests.load();
        m.uptime_sec = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - start_).count());
        return m;
    }

    static std::string to_json(const Metrics& m) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(2)
            << "{\"cpu\":" << m.sys_cpu
            << ",\"ram_mb\":" << m.ram_mb
            << ",\"sse_clients\":" << m.sse_clients
            << ",\"requests\":" << m.total_requests
            << ",\"uptime_sec\":" << m.uptime_sec << "}";
        return oss.str();
    }

private:
    std::mutex mu_;
    std::chrono::steady_clock::time_point start_;
    uint64_t prev_idle_ = 0;
    uint64_t prev_total_ = 0;
    double last_cpu_ = 0.0;
};

static MetricsSampler g_sampler;

BOOL WINAPI console_ctrl_handler(DWORD ctrl_type) {
    if (ctrl_type == CTRL_C_EVENT || ctrl_type == CTRL_BREAK_EVENT) {
        g_running.store(false);
        SOCKET s = g_listen_sock.load();
        if (s != INVALID_SOCKET) {
            closesocket(s); // Unblocks accept()
        }
        return TRUE;
    }
    return FALSE;
}

// Embedded HTML dashboard demonstrating live browser EventSource (SSE)
static const char* kDashboardHtml = R"HTML(<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>C++ HTTP/1.1 + SSE Live Monitor</title>
<style>
  body { font-family: system-ui, sans-serif; background: #0f172a; color: #e2e8f0; margin: 0; padding: 2rem; }
  .wrap { max-width: 760px; margin: 0 auto; }
  h1 { margin: 0 0 .25rem; font-size: 1.5rem; color: #38bdf8; }
  .sub { color: #94a3b8; margin-bottom: 1.5rem; font-size: .95rem; }
  .grid { display: grid; grid-template-columns: repeat(4, 1fr); gap: 1rem; margin-bottom: 1.5rem; }
  .card { background: #1e293b; border: 1px solid #334155; border-radius: 10px; padding: 1rem; }
  .label { font-size: .75rem; text-transform: uppercase; color: #94a3b8; }
  .val { font-size: 1.5rem; font-weight: 700; margin-top: .25rem; }
  canvas { width: 100%; height: 150px; background: #1e293b; border: 1px solid #334155; border-radius: 10px; }
  .log { margin-top: 1rem; background: #020617; border: 1px solid #334155; border-radius: 8px; padding: .75rem; font-family: monospace; font-size: .8rem; max-height: 150px; overflow-y: auto; }
  .badge { display: inline-block; padding: .15rem .5rem; border-radius: 99px; font-size: .75rem; background: #065f46; color: #6ee7b7; }
</style>
</head>
<body>
<div class="wrap">
  <h1>C++ HTTP/1.1 + Server-Sent Events (SSE) <span id="status" class="badge">Connecting...</span></h1>
  <div class="sub">Zero dependencies. Pure Winsock2 + Win32 APIs pushing live telemetry over <code>GET /events</code>.</div>
  <div class="grid">
    <div class="card"><div class="label">System CPU</div><div class="val" id="cpu">--%</div></div>
    <div class="card"><div class="label">Server RAM</div><div class="val" id="ram">-- MB</div></div>
    <div class="card"><div class="label">SSE Clients</div><div class="val" id="clients">--</div></div>
    <div class="card"><div class="label">Requests</div><div class="val" id="reqs">--</div></div>
  </div>
  <canvas id="chart" width="760" height="150"></canvas>
  <div class="log" id="log"></div>
</div>
<script>
const history = [];
const canvas = document.getElementById('chart');
const ctx = canvas.getContext('2d');
const logEl = document.getElementById('log');
const es = new EventSource('/events');

es.onopen = () => {
  document.getElementById('status').textContent = 'Live SSE Connected';
};
es.onerror = () => {
  document.getElementById('status').textContent = 'Reconnecting...';
};
es.addEventListener('metrics', (e) => {
  const m = JSON.parse(e.data);
  document.getElementById('cpu').textContent = m.cpu.toFixed(1) + '%';
  document.getElementById('ram').textContent = m.ram_mb.toFixed(2) + ' MB';
  document.getElementById('clients').textContent = m.sse_clients;
  document.getElementById('reqs').textContent = m.requests;
  history.push(m.cpu);
  if (history.length > 60) history.shift();
  draw();
  const line = document.createElement('div');
  line.textContent = `[id=${e.lastEventId}] data: ${e.data}`;
  logEl.prepend(line);
  while (logEl.children.length > 20) logEl.removeChild(logEl.lastChild);
});

function draw() {
  ctx.clearRect(0, 0, canvas.width, canvas.height);
  ctx.strokeStyle = '#334155';
  ctx.beginPath();
  for (let y = 0; y <= 150; y += 37.5) { ctx.moveTo(0, y); ctx.lineTo(canvas.width, y); }
  ctx.stroke();
  if (history.length < 2) return;
  ctx.strokeStyle = '#38bdf8';
  ctx.lineWidth = 2.5;
  ctx.beginPath();
  history.forEach((v, i) => {
    const x = (i / 59) * canvas.width;
    const y = canvas.height - (Math.min(100, Math.max(0, v)) / 100) * (canvas.height - 16) - 8;
    i === 0 ? ctx.moveTo(x, y) : ctx.lineTo(x, y);
  });
  ctx.stroke();
}
</script>
</body>
</html>)HTML";

static std::string http_response(const char* status, const char* content_type,
                                 const std::string& body) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << status << "\r\n"
        << "Content-Type: " << content_type << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Connection: close\r\n"
        << "Access-Control-Allow-Origin: *\r\n\r\n"
        << body;
    return oss.str();
}

static void handle_client(TcpSocket client) {
    char buf[4096];
    int received = recv(client.get(), buf, sizeof(buf) - 1, 0);
    if (received <= 0) return;
    buf[received] = '\0';

    std::string raw_req(buf, static_cast<std::size_t>(received));
    std::istringstream iss(raw_req);
    std::string method, path, version;
    iss >> method >> path >> version;

    g_total_requests.fetch_add(1);
    std::cout << "  [" << method << "] " << path << "\n";

    if (path == "/" || path == "/index.html") {
        send_all(client.get(), http_response("200 OK", "text/html; charset=utf-8", kDashboardHtml));
        return;
    }

    if (path == "/api/metrics") {
        auto json = MetricsSampler::to_json(g_sampler.sample());
        send_all(client.get(), http_response("200 OK", "application/json", json));
        return;
    }

    if (path == "/echo") {
        send_all(client.get(), http_response("200 OK", "text/plain; charset=utf-8", raw_req));
        return;
    }

    if (path == "/events") {
        // Server-Sent Events (SSE) protocol headers
        std::string headers =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/event-stream\r\n"
            "Cache-Control: no-cache\r\n"
            "Connection: keep-alive\r\n"
            "Access-Control-Allow-Origin: *\r\n\r\n"
            ": connected to C++ SSE server\n\n";
        if (!send_all(client.get(), headers)) return;

        g_sse_clients.fetch_add(1);
        uint64_t event_id = 1;
        while (g_running.load()) {
            auto json = MetricsSampler::to_json(g_sampler.sample());
            std::ostringstream frame;
            frame << "id: " << event_id++ << "\n"
                  << "event: metrics\n"
                  << "data: " << json << "\n\n";
            if (!send_all(client.get(), frame.str())) {
                break; // Client disconnected
            }
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        g_sse_clients.fetch_sub(1);
        return;
    }

    send_all(client.get(), http_response("404 Not Found", "text/plain", "404 Not Found\n"));
}

int main(int argc, char* argv[]) {
    int port = 8080;
    if (argc > 1) {
        port = std::stoi(argv[1]);
    }

    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
    WinsockGuard wsa;

    TcpSocket server(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!server.valid()) {
        std::cerr << "socket() failed\n";
        return 1;
    }

    int opt = 1;
    setsockopt(server.get(), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(static_cast<u_short>(port));

    if (bind(server.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        std::cerr << "bind() failed on port " << port << " (already in use?)\n";
        return 1;
    }
    if (listen(server.get(), SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "listen() failed\n";
        return 1;
    }
    g_listen_sock.store(server.get());

    std::cout << "=== 03: C++ HTTP/1.1 + SSE Web Server ===\n";
    std::cout << "Listening on http://127.0.0.1:" << port << "\n";
    std::cout << "Endpoints:\n"
              << "  /             -> Live HTML/JS SSE Dashboard\n"
              << "  /events       -> Server-Sent Events (text/event-stream)\n"
              << "  /api/metrics  -> JSON CPU/RAM snapshot\n"
              << "  /echo         -> Raw HTTP request inspector\n"
              << "Press Ctrl+C to stop.\n\n";

    while (g_running.load()) {
        sockaddr_in client_addr{};
        int client_len = sizeof(client_addr);
        SOCKET client_fd = accept(server.get(), reinterpret_cast<sockaddr*>(&client_addr), &client_len);
        if (client_fd == INVALID_SOCKET) {
            if (!g_running.load()) break;
            continue;
        }
        std::thread(handle_client, TcpSocket(client_fd)).detach();
    }

    std::cout << "\nServer stopped cleanly.\n";
    return 0;
}
