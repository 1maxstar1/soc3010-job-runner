## 1. Design in one diagram

![The three programs, the two machines, the connections, the job table and the journal](../diagram.svg)

The **client** runs anywhere, sends one request and exits. The **server** is one process
on machine A with one thread per connection; all jobs live in one table in its memory,
guarded by one mutex. Every change of that table is first appended to `jobs.log` on
machine A's disk, and each finished job's output is kept in `out/<id>` next to it. The
**worker** is one process on machine B; it connects to the server (so the server needs no
list of workers), runs each job as `/bin/sh -c "<command>"` in its own process group, and
reads the job's stdout and stderr through a pipe.
