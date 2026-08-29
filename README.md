# Multi-Threaded HTTP/1.1 Web Server (C++17)

A high-concurrency HTTP/1.1 web server engineered from scratch in **C++17** utilizing low-level POSIX sockets and a custom thread pool architecture.

## Architecture & Features
- **POSIX Sockets:** Non-blocking connection lifecycle with `SO_REUSEADDR` for high-throughput port reuse.
- **Custom Worker Thread Pool:** Fixed-worker task queue leveraging `std::mutex` and `std::condition_variable` to eliminate per-request thread spawn overhead.
- **Protocol Parsing:** Lightweight stream parsing for HTTP/1.1 headers and formatted JSON payload dispatch.

## Build and Run
```bash
make
./server
```
Test with curl:
```bash
curl -i http://localhost:8080
```
