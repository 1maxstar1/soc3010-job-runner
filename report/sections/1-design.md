## 1. Design in one diagram

![The three programs, the two machines, the connections, the job table and the journal](../diagram.svg)

The client can run on any machine. It sends one request and exits. The server is one
process on machine A with one thread per connection. All jobs are kept in one table in
its memory, protected by one mutex. Each change to that table is first appended to
`jobs.log` on machine A's disk, and the output of each finished job is saved next to it
in `out/<id>`. The worker is one process on machine B. It connects to the server, so the
server never needs a list of workers. It runs each job as `/bin/sh -c "<command>"` in the
job's own process group and reads the job's stdout and stderr through a pipe.
