#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <cstring>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>

class ThreadPool {
public:
    ThreadPool(size_t threads) : stop(false) {
        for (size_t i = 0; i < threads; ++i) {
            workers.emplace_back([this] {
                while (true) {
                    int client_socket;
                    {
                        std::unique_lock<std::mutex> lock(this->queue_mutex);
                        this->cv.wait(lock, [this] { return this->stop || !this->tasks.empty(); });
                        if (this->stop && this->tasks.empty()) return;
                        client_socket = this->tasks.front();
                        this->tasks.pop();
                    }
                    handle_client(client_socket);
                }
            });
        }
    }

    void enqueue(int socket_fd) {
        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            tasks.push(socket_fd);
        }
        cv.notify_one();
    }

    ~ThreadPool() {
        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            stop = true;
        }
        cv.notify_all();
        for (std::thread &worker : workers) {
            if (worker.joinable()) worker.join();
        }
    }

private:
    std::vector<std::thread> workers;
    std::queue<int> tasks;
    std::mutex queue_mutex;
    std::condition_variable cv;
    bool stop;

    static std::string build_response(std::string_view status, std::string_view content_type, std::string_view body) {
        std::string res;
        res.reserve(160 + body.size());
        res += "HTTP/1.1 ";
        res += status;
        res += "\r\nContent-Type: ";
        res += content_type;
        res += "\r\nContent-Length: ";
        res += std::to_string(body.size());
        res += "\r\nConnection: close\r\n\r\n";
        res += body;
        return res;
    }

    void handle_client(int client_socket) {
        char buffer[4096] = {0};
        ssize_t bytes_read = read(client_socket, buffer, sizeof(buffer) - 1);
        if (bytes_read <= 0) {
            close(client_socket);
            return;
        }

        // Zero-copy parsing over the raw socket buffer using std::string_view
        std::string_view raw(buffer, static_cast<size_t>(bytes_read));
        size_t line_end = raw.find("\r\n");
        if (line_end == std::string_view::npos) {
            std::string resp = build_response("400 Bad Request", "application/json", R"({"error":"Malformed request line"})");
            send(client_socket, resp.c_str(), resp.size(), 0);
            close(client_socket);
            return;
        }

        std::string_view request_line = raw.substr(0, line_end);
        size_t sp1 = request_line.find(' ');
        size_t sp2 = (sp1 == std::string_view::npos) ? std::string_view::npos : request_line.find(' ', sp1 + 1);
        if (sp1 == std::string_view::npos || sp2 == std::string_view::npos) {
            std::string resp = build_response("400 Bad Request", "application/json", R"({"error":"Invalid HTTP syntax"})");
            send(client_socket, resp.c_str(), resp.size(), 0);
            close(client_socket);
            return;
        }

        std::string_view method = request_line.substr(0, sp1);
        std::string_view path = request_line.substr(sp1 + 1, sp2 - sp1 - 1);

        size_t header_end = raw.find("\r\n\r\n");
        std::string_view req_body = (header_end != std::string_view::npos) ? raw.substr(header_end + 4) : std::string_view{};

        std::string response;
        if (method == "GET" && path == "/") {
            response = build_response("200 OK", "application/json", R"({"status":"OK","message":"High-throughput C++17 Server Active"})");
        } else if (method == "GET" && path == "/health") {
            response = build_response("200 OK", "application/json", R"({"healthy":true})");
        } else if (method == "POST" && path == "/echo") {
            response = build_response("200 OK", "text/plain", req_body);
        } else if (method == "GET" && path.find("..") == std::string_view::npos) {
            // Static file delivery from current working directory (e.g., GET /README.md)
            std::string filepath(path.substr(1));
            std::ifstream file(filepath, std::ios::binary);
            if (file) {
                std::ostringstream ss;
                ss << file.rdbuf();
                response = build_response("200 OK", "text/plain", ss.str());
            } else {
                response = build_response("404 Not Found", "application/json", R"({"error":"Resource not found"})");
            }
        } else {
            response = build_response("405 Method Not Allowed", "application/json", R"({"error":"Unsupported method"})");
        }

        send(client_socket, response.c_str(), response.size(), 0);
        close(client_socket);
    }
};

int main() {
    int server_fd;
    struct sockaddr_in address;
    int opt = 1;
    int port = 8080;

    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        perror("Socket creation failed");
        return 1;
    }

    setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    address.sin_family = AF_INET;
    address.sin_addr.s_addr = INADDR_ANY;
    address.sin_port = htons(port);

    if (bind(server_fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        perror("Bind failed");
        return 1;
    }

    if (listen(server_fd, 100) < 0) {
        perror("Listen failed");
        return 1;
    }

    std::cout << "[Server] High-performance HTTP/1.1 server listening on port " << port << "...\n";
    ThreadPool pool(4);

    while (true) {
        socklen_t addrlen = sizeof(address);
        int client_socket = accept(server_fd, (struct sockaddr *)&address, &addrlen);
        if (client_socket >= 0) {
            pool.enqueue(client_socket);
        }
    }

    close(server_fd);
    return 0;
}
