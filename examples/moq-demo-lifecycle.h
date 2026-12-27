/* SPDX-License-Identifier: MIT
 * Shared by the single-endpoint MoQ publisher and subscriber demos.
 * The first QUIC timer and its callbacks belong to the same loop.
 */
#ifndef IMQUIC_DEMO_LIFECYCLE_H
#define IMQUIC_DEMO_LIFECYCLE_H

#include <stdlib.h>
#include <imquic/imquic.h>

/* Exported by this revision (src/internal/loop.h). Its imquic_deinit()
 * frees protocol state without stopping or joining the loop thread. */
extern void imquic_loop_deinit(void);

typedef struct demo_endpoint_call {
	imquic_endpoint *endpoint;
	imquic_connection *closing;
	void (*action)(struct demo_endpoint_call *);
	GAsyncQueue *done;
} demo_endpoint_call;

static gboolean demo_call_on_loop(void *data) {
	demo_endpoint_call *call = data;
	call->action(call);
	g_async_queue_push(call->done, call);
	return G_SOURCE_REMOVE;
}

/* Only call from the application thread. Do not wait on the loop itself. */
static void demo_invoke(demo_endpoint_call *call, void (*action)(demo_endpoint_call *)) {
	call->action = action;
	call->done = g_async_queue_new();
	if(imquic_schedule_timer(0, demo_call_on_loop, call) == NULL ||
			g_async_queue_timeout_pop(call->done, 3 * G_USEC_PER_SEC) != call) {
		g_printerr("Endpoint event loop did not respond\n");
		exit(1);
	}
	g_async_queue_unref(call->done);
}

static void demo_start(demo_endpoint_call *call) {
	imquic_start_endpoint(call->endpoint);
}

static void demo_release(demo_endpoint_call *call) {
	imquic_shutdown_endpoint(call->endpoint);
	if(call->closing != NULL)
		imquic_connection_unref(call->closing);
}

/* imquic_close_connection waits for network work. Keep the connection
 * alive across that wait. Serialize endpoint release with its callbacks. */
static void demo_finish(demo_endpoint_call *call, void (*prepare)(demo_endpoint_call *)) {
	demo_invoke(call, prepare);
	if(call->closing != NULL)
		imquic_close_connection(call->closing, 0, NULL);
	demo_invoke(call, demo_release);
	/* Only the main thread may join, after the last endpoint is gone. */
	imquic_loop_deinit();
}

#endif
