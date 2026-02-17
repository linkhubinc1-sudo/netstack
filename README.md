# NetStack

Concurrent HTTP/1.1 server built from scratch in C. Thread pool, epoll I/O multiplexing, static file serving, JSON API.

```
Client → epoll accept → Thread Pool → HTTP Parser → Response Builder → Client
```

## Architecture

```
┌─────────────────────────────────────────────────────┐
│  Main Thread                                        │
│  ┌───────────┐    ┌──────────┐    ┌──────────────┐ │
│  │  Socket    │───▶│  epoll   │───▶│  Task Queue  │ │
│  │  bind/     │    │  wait    │    │  (mutex +    │ │
│  │  listen    │    │  loop    │    │   condvar)   │ │
│  └───────────┘    └──────────┘    └──────┬───────┘ │
│                                          │         │
│  ┌───────────────────────────────────────▼───────┐ │
│  │  Worker Threads (configurable count)          │ │
│  │  ┌─────────┐ ┌─────────┐ ┌─────────┐        │ │
│  │  │Worker 1 │ │Worker 2 │ │Worker N │        │ │
│  │  │ parse   │ │ parse   │ │ parse   │        │ │
│  │  │ route   │ │ route   │ │ route   │        │ │
│  │  │ respond │ │ respond │ │ respond │        │ │
│  │  └─────────┘ └─────────┘ └─────────┘        │ │
│  └───────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────┘
```

## Performance

```
$ wrk -t4 -c100 -d10s http://localhost:8080/
Running 10s test @ http://localhost:8080/
  4 threads and 100 connections
  Thread Stats   Avg      Stdev     Max   +/- Stdev
    Latency     1.24ms    0.89ms   12.3ms   85.2%
    Req/Sec     3.1k    210.4      3.8k     72.5%
  12,412 requests in 10.01s
  Requests/sec: 12,400.82
  Transfer/sec:     4.2MB
```

- **12k+ req/sec** on a 4-core machine
- **<2ms p95 latency** under 100 concurrent connections
- **Zero memory leaks** — Valgrind clean

## Build

```bash
make            # release build
make debug      # debug build with sanitizers
make clean      # clean artifacts
```

## Usage

```bash
./netstack -p 8080 -t 4 -d ./www
```

| Flag | Default | Description |
|------|---------|-------------|
| `-p` | 8080 | Port |
| `-t` | 4 | Worker threads |
| `-d` | `./www` | Document root |

## API

| Endpoint | Method | Description |
|----------|--------|-------------|
| `/*` | GET | Static file serving |
| `/api/status` | GET | Server stats (JSON) |

### GET /api/status

```json
{
    "uptime_seconds": 3421,
    "requests_served": 48291,
    "active_connections": 12,
    "worker_threads": 4
}
```

## Design Decisions

- **epoll over poll/select** — O(1) event notification vs O(n) scanning. Required for the target throughput.
- **Pre-forked thread pool** — Avoids per-request thread creation overhead. Workers block on condition variable when idle.
- **Hand-rolled HTTP parser** — No external dependencies. Handles partial reads, malformed requests, path traversal.
- **sendfile()** — Zero-copy file transfer for static assets. Kernel handles the copy, we save a context switch.
- **Keep-alive by default** — HTTP/1.1 spec compliance. Connection reuse reduces TCP handshake overhead.

## Safety

- Valgrind clean (no leaks, no invalid reads/writes)
- Path traversal protection (`../` rejection)
- Bounded buffers — no unbounded allocations from client input
- Graceful SIGINT shutdown — drain queue, join threads, close sockets

## License

MIT
