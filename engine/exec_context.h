#ifndef RYGAR_EXEC_CONTEXT_H
#define RYGAR_EXEC_CONTEXT_H
/* One scheduler across both native code regions. A handoff is not a scheduling
 * boundary: preserve the one-instruction-after-IRQ contract and EI delay. */
typedef struct rygar_exec_context {
    uint64_t origin;
    uint32_t ticks,deadline,refresh,executed;
} rygar_exec_context_t;
int rygar_run_hot(rygar_machine_t *,uint64_t,rygar_exec_context_t *,int);
int rygar_run_cold(rygar_machine_t *,uint64_t,rygar_exec_context_t *,int);
#endif
