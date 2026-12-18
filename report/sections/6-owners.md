## 6. Who owns what

Team 6. Team leader: Ayubkhon Anvarov (U2010034). The same table is in `README.md`.

| Component | Owner | Where |
|---|---|---|
| Protocol and client | Otabek Ibragimov (U2310094) | `src/client.c`, `src/common.h`, `docs/protocol.md` |
| Scheduler and policy | Ruslanbek Bozorov (U2310063) | `src/server.c`: `pick_next`, `effective_prio`, `dispatch` |
| Worker and limits | Denis Tagayev (U2310263) | `src/worker.c` |
| Durability and recovery | Abdulbosit Yo'ldoshev (U2310293) | `src/server.c`: `apply`, `journal_line`, `set_state`, `recover`, cancel, worker disconnect |
| Operations and report, with testing and load | Ayubkhon Anvarov (U2010034) | `Makefile`, `tests/check.sh`, `.github/workflows/check.yml`, `report.pdf` |
