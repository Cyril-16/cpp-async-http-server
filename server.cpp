#include <iostream>
#include <string>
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

    void handle_client(int client_socket) {
        char buffer[1024] = {0};
        read(client_socket, buffer, 1024);

        std::string body = "{\"status\": \"OK\", \"message\": \"High-throughput C++ Server Active\"}";
        std::string response = "HTTP/1.1 200 OK\r\n"
                               "Content-Type: application/json\r\n"
                               "Content-Length: " + std::to_string(body.length()) + "\r\n"
                               "Connection: close\r\n\r\n" + body;

        send(client_socket, response.c_str(), response.length(), 0);
        close(client_socket);
    }
};

int main() {
    int server_fd;
    struct sockaddr_in address;
    int opt = 1;
    int port = 8080;

    if ((server_fd = socket(AF_INET, SOCK_STREAM, 0)) == 0) {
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

    std::cout << "[Server] High-performance HTTP server listening on port " << port << "...\n";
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
