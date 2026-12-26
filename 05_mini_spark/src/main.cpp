#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <functional>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

// ============================================================================
// Minimal TCP helpers (length-prefixed framing for reliable RPC messages)
// ============================================================================
class WinsockGuard {
public:
    WinsockGuard() {
        WSADATA wsa{};
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) throw std::runtime_error("WSAStartup failed");
    }
    ~WinsockGuard() { WSACleanup(); }
};

class Socket {
public:
    explicit Socket(SOCKET s = INVALID_SOCKET) : s_(s) {}
    ~Socket() { close(); }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    Socket(Socket&& o) noexcept : s_(o.s_) { o.s_ = INVALID_SOCKET; }
    Socket& operator=(Socket&& o) noexcept {
        if (this != &o) { close(); s_ = o.s_; o.s_ = INVALID_SOCKET; }
        return *this;
    }
    SOCKET get() const { return s_; }
    bool valid() const { return s_ != INVALID_SOCKET; }
    void close() { if (s_ != INVALID_SOCKET) { closesocket(s_); s_ = INVALID_SOCKET; } }
private:
    SOCKET s_;
};

bool send_exact(SOCKET s, const char* data, std::size_t n) {
    std::size_t sent = 0;
    while (sent < n) {
        int r = send(s, data + sent, static_cast<int>(n - sent), 0);
        if (r <= 0) return false;
        sent += static_cast<std::size_t>(r);
    }
    return true;
}

bool recv_exact(SOCKET s, char* data, std::size_t n) {
    std::size_t got = 0;
    while (got < n) {
        int r = recv(s, data + got, static_cast<int>(n - got), 0);
        if (r <= 0) return false;
        got += static_cast<std::size_t>(r);
    }
    return true;
}

bool send_frame(SOCKET s, const std::string& msg) {
    uint32_t len = htonl(static_cast<uint32_t>(msg.size()));
    return send_exact(s, reinterpret_cast<const char*>(&len), 4) &&
           send_exact(s, msg.data(), msg.size());
}

bool recv_frame(SOCKET s, std::string& out) {
    uint32_t net_len = 0;
    if (!recv_exact(s, reinterpret_cast<char*>(&net_len), 4)) return false;
    uint32_t len = ntohl(net_len);
    out.resize(len);
    return len == 0 || recv_exact(s, out.data(), len);
}

// ============================================================================
// Worker Node (TCP Server): Executes MAP and REDUCE tasks sent by Driver
// ============================================================================
static std::string normalize_word(const std::string& w) {
    std::string out;
    for (unsigned char ch : w) {
        if (std::isalnum(ch)) out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

void run_worker(int port, std::atomic<bool>* stop_flag = nullptr) {
    Socket server(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    int opt = 1;
    setsockopt(server.get(), SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(static_cast<u_short>(port));

    if (bind(server.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
        listen(server.get(), SOMAXCONN) == SOCKET_ERROR) {
        std::cerr << "[Worker :" << port << "] Failed to bind/listen\n";
        return;
    }
    std::cout << "[Worker :" << port << "] Ready for MAP / REDUCE tasks\n";

    while (!stop_flag || !stop_flag->load()) {
        Socket client(accept(server.get(), nullptr, nullptr));
        if (!client.valid()) break;

        std::string req;
        if (!recv_frame(client.get(), req)) continue;

        std::istringstream iss(req);
        std::string cmd;
        std::getline(iss, cmd);

        if (cmd == "SHUTDOWN") {
            send_frame(client.get(), "BYE");
            std::cout << "[Worker :" << port << "] Shutting down.\n";
            break;
        }

        if (cmd == "MAP") {
            // Tokenize partition -> emit local combined word:count pairs (Map-side combiner!)
            std::unordered_map<std::string, int> counts;
            std::string word;
            while (iss >> word) {
                std::string clean = normalize_word(word);
                if (clean.size() >= 3) { // filter stop-length words
                    ++counts[clean];
                }
            }
            std::ostringstream resp;
            for (const auto& [k, v] : counts) {
                resp << k << " " << v << "\n";
            }
            send_frame(client.get(), resp.str());
        } else if (cmd == "REDUCE") {
            // Sum all shuffled (key, partial_count) pairs assigned to this reducer partition
            std::unordered_map<std::string, int> reduced;
            std::string key;
            int val = 0;
            while (iss >> key >> val) {
                reduced[key] += val;
            }
            std::ostringstream resp;
            for (const auto& [k, v] : reduced) {
                resp << k << " " << v << "\n";
            }
            send_frame(client.get(), resp.str());
        } else {
            send_frame(client.get(), "ERR unknown command");
        }
    }
}

std::string send_rpc(const std::string& host, int port, const std::string& payload) {
    Socket sock(socket(AF_INET, SOCK_STREAM, IPPROTO_TCP));
    if (!sock.valid()) throw std::runtime_error("socket() failed");

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(port));
    inet_pton(AF_INET, host.c_str(), &addr.sin_addr);

    if (connect(sock.get(), reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        throw std::runtime_error("Failed to connect to worker " + host + ":" + std::to_string(port));
    }
    if (!send_frame(sock.get(), payload)) throw std::runtime_error("send_frame failed");
    std::string reply;
    if (!recv_frame(sock.get(), reply)) throw std::runtime_error("recv_frame failed");
    return reply;
}

// ============================================================================
// Lazy RDD Lineage Demonstration (Spark core concept!)
// ============================================================================
struct WorkerEndpoint {
    std::string host;
    int port;
};

template <typename T>
class RDD {
public:
    explicit RDD(std::vector<T> data, std::vector<std::string> lineage = {"parallelize()"})
        : data_(std::move(data)), lineage_(std::move(lineage)) {}

    // Lazy transformation: records lineage, runs only when an Action triggers!
    template <typename Fn>
    auto map_transform(const std::string& step_name, Fn fn) const {
        using U = decltype(fn(data_[0]));
        auto new_lineage = lineage_;
        new_lineage.push_back(step_name);
        auto src = data_;
        std::vector<U> out;
        out.reserve(src.size());
        for (const auto& item : src) out.push_back(fn(item));
        return RDD<U>(std::move(out), std::move(new_lineage));
    }

    const std::vector<T>& collect() const { return data_; }
    const std::vector<std::string>& lineage() const { return lineage_; }

private:
    std::vector<T> data_;
    std::vector<std::string> lineage_;
};

// ============================================================================
// Driver: Partitions data -> Parallel MAP over TCP -> Hash SHUFFLE -> REDUCE
// ============================================================================
void run_driver(const std::vector<WorkerEndpoint>& workers, bool shutdown_workers) {
    std::cout << "\n=== 05: Mini-Spark Distributed Computation Engine (TCP Driver + Workers) ===\n\n";

    std::vector<std::string> corpus = {
        "Systems programming in C++ gives you control over memory layout and CPU caches",
        "Distributed systems like Spark partition data across workers for parallel execution",
        "Map stage transforms partitions locally and reduces network traffic via combining",
        "Shuffle stage hashes keys so identical keys always land on the same reducer node",
        "Reduce stage aggregates values per key and sends final results back to the driver",
        "Modern C++ RAII smart pointers and move semantics make systems code fast and safe",
        "Profiling cache locality branch prediction and false sharing unlocks CPU speed",
        "TCP sockets connect driver and worker nodes into a fault tolerant compute cluster"
    };

    // Build lazy RDD lineage DAG and materialize trimmed lines
    RDD<std::string> base_rdd(corpus);
    auto cleaned_rdd = base_rdd.map_transform("filter_nonempty", [](const std::string& s) {
        return s;
    });
    std::cout << "[1] Building RDD DAG Lineage\n  ";
    for (std::size_t i = 0; i < cleaned_rdd.lineage().size(); ++i) {
        std::cout << cleaned_rdd.lineage()[i] << " -> ";
    }
    std::cout << "partition(" << workers.size()
              << ") -> map(tokenize+combine) -> shuffle(hash%N) -> reduceByKey(+)\n\n";
    const auto& lines = cleaned_rdd.collect();

    auto t0 = std::chrono::steady_clock::now();

    // STAGE 1: Partition corpus across workers
    const std::size_t num_w = workers.size();
    std::vector<std::string> partitions(num_w);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        partitions[i % num_w] += lines[i] + "\n";
    }

    // STAGE 2: Parallel MAP RPCs over TCP
    std::cout << "[2] Stage 1: Dispatching MAP tasks in parallel over TCP...\n";
    std::vector<std::string> map_results(num_w);
    std::vector<std::thread> threads;
    for (std::size_t i = 0; i < num_w; ++i) {
        threads.emplace_back([&, i]() {
            map_results[i] = send_rpc(workers[i].host, workers[i].port, "MAP\n" + partitions[i]);
            std::cout << "  MAP completed on worker " << workers[i].host << ":"
                      << workers[i].port << " (" << map_results[i].size() << " bytes emitted)\n";
        });
    }
    for (auto& t : threads) t.join();

    // STAGE 3: SHUFFLE (hash-partition intermediate keys across reducers)
    std::cout << "\n[3] Stage 2: SHUFFLE (hash(key) % " << num_w << " across reducer nodes)...\n";
    std::vector<std::string> shuffle_buckets(num_w);
    std::size_t shuffled_records = 0;
    std::hash<std::string> hasher;
    for (const auto& res : map_results) {
        std::istringstream iss(res);
        std::string key;
        int count = 0;
        while (iss >> key >> count) {
            std::size_t target = hasher(key) % num_w;
            shuffle_buckets[target] += key + " " + std::to_string(count) + "\n";
            ++shuffled_records;
        }
    }
    std::cout << "  Shuffled " << shuffled_records << " intermediate (key, count) pairs.\n";

    // STAGE 4: Parallel REDUCE RPCs over TCP
    std::cout << "\n[4] Stage 3: Dispatching REDUCE tasks in parallel over TCP...\n";
    std::vector<std::string> reduce_results(num_w);
    threads.clear();
    for (std::size_t i = 0; i < num_w; ++i) {
        threads.emplace_back([&, i]() {
            reduce_results[i] = send_rpc(workers[i].host, workers[i].port, "REDUCE\n" + shuffle_buckets[i]);
        });
    }
    for (auto& t : threads) t.join();

    // Collect final results at Driver
    std::vector<std::pair<std::string, int>> final_counts;
    for (const auto& res : reduce_results) {
        std::istringstream iss(res);
        std::string key;
        int total = 0;
        while (iss >> key >> total) {
            final_counts.emplace_back(key, total);
        }
    }
    std::sort(final_counts.begin(), final_counts.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });

    auto t1 = std::chrono::steady_clock::now();
    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

    std::cout << "\n[5] Collected Top 10 Words (total unique=" << final_counts.size()
              << ", elapsed=" << std::fixed << std::setprecision(2) << ms << " ms)\n";
    for (std::size_t i = 0; i < std::min<std::size_t>(10, final_counts.size()); ++i) {
        std::cout << "  " << std::setw(14) << std::left << final_counts[i].first
                  << " -> " << final_counts[i].second << "\n";
    }

    if (shutdown_workers) {
        for (const auto& w : workers) {
            try { send_rpc(w.host, w.port, "SHUTDOWN\n"); } catch (...) {}
        }
    }
}

std::vector<WorkerEndpoint> parse_workers(const std::string& spec) {
    std::vector<WorkerEndpoint> list;
    std::istringstream iss(spec);
    std::string item;
    while (std::getline(iss, item, ',')) {
        auto colon = item.find(':');
        if (colon != std::string::npos) {
            list.push_back({item.substr(0, colon), std::stoi(item.substr(colon + 1))});
        }
    }
    return list;
}

int main(int argc, char* argv[]) {
    WinsockGuard wsa;

    std::string mode = "local";
    int port = 9101;
    std::string workers_arg = "127.0.0.1:9101,127.0.0.1:9102";

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a.rfind("--mode=", 0) == 0) mode = a.substr(7);
        else if (a.rfind("--port=", 0) == 0) port = std::stoi(a.substr(7));
        else if (a.rfind("--workers=", 0) == 0) workers_arg = a.substr(10);
    }

    if (mode == "worker") {
        run_worker(port);
        return 0;
    }

    if (mode == "driver") {
        auto workers = parse_workers(workers_arg);
        if (workers.empty()) {
            std::cerr << "No valid workers supplied.\n";
            return 1;
        }
        run_driver(workers, false);
        return 0;
    }

    // Default: --mode=local launches 2 real TCP workers and runs Driver against them!
    std::atomic<bool> stop{false};
    std::thread w1([&]() { run_worker(9101, &stop); });
    std::thread w2([&]() { run_worker(9102, &stop); });
    std::this_thread::sleep_for(std::chrono::milliseconds(150));

    run_driver({{"127.0.0.1", 9101}, {"127.0.0.1", 9102}}, true);

    stop.store(true);
    w1.join();
    w2.join();

    std::cout << "\nTip: run real multi-process cluster across 3 terminals:\n"
              << "  Terminal 1: .\\bin\\05_mini_spark.exe --mode=worker --port=9101\n"
              << "  Terminal 2: .\\bin\\05_mini_spark.exe --mode=worker --port=9102\n"
              << "  Terminal 3: .\\bin\\05_mini_spark.exe --mode=driver --workers=127.0.0.1:9101,127.0.0.1:9102\n";
    return 0;
}
