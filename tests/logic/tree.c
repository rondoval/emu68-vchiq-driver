/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * tree.c - the logic tier's program for what vchiq.device takes from the
 * device tree and does with it (tests/README.md): devtree_parse.c over a tree
 * the harness serves, then the checks and the page lists of vchiq_bulk.c.
 *
 *     LogicTree tree=<file> <step>...
 *
 * Each step, then the state after it as step.N.*:
 *
 *     tree=<file>              the blob to serve. Always the first step.
 *     window=<address>,<size>  the block cma.resource gave
 *     parse                    DevTreeParse()
 *     bulk=<address>,<size>    a transmit of this buffer: whether it is taken, whether its cache
 *                              lines are looked after, and its page list
 */

#include "vchiq/src/devtree_parse.c"
#include "vchiq/src/vchiq_bulk.c"

#include <emu68test/kv.h>
#include <emu68test/logic.h>

#define PAGELIST_WORDS (VCHIQ_PAGELIST_SLOT_SIZE / sizeof(ULONG))

static BOOL served; /* a tree is there */

/**
 * vq_queue_message() - Stand-in for vchiq_tx.c's: no step sends one.
 * @ctx: the core context
 * @msgid: the message's id
 * @data: its payload
 * @size: the payload's size in bytes
 * @timeout_us: how long to wait for room
 * @poll: whether it may poll meanwhile
 *
 * Return: VQERR_NOCONNECTION.
 */
s32 vq_queue_message(struct vchiq_ctx *ctx, u32 msgid, const void *data, u32 size, u32 timeout_us, BOOL poll)
{
	(void)ctx;
	(void)msgid;
	(void)data;
	(void)size;
	(void)timeout_us;
	(void)poll;
	return VQERR_NOCONNECTION;
}

/**
 * vq_make_service_callback() - Stand-in for vchiq_rx.c's: no bulk completes here.
 * @ctx: the core context
 * @svc: the service
 * @reason: why it is called
 * @bulk: the bulk
 * @bulk_actual: the bytes it moved
 */
void vq_make_service_callback(struct vchiq_ctx *ctx, struct vchiq_service *svc, u32 reason, const struct vchiq_bulk *bulk,
                              s32 bulk_actual)
{
	(void)ctx;
	(void)svc;
	(void)reason;
	(void)bulk;
	(void)bulk_actual;
}

/**
 * step_tree() - Serve a blob.
 * @context: the device base.
 * @prefix: the step's prefix.
 * @operands: the file.
 *
 * Return: FALSE for a file that is no tree.
 */
static BOOL step_tree(void *context, const char *prefix, const char *operands)
{
	(void)context;
	(void)prefix;
	served = operands != NULL && logic_devicetree_file(operands) != NULL;
	return served;
}

/**
 * step_window() - Say which block cma.resource gave.
 * @context: the device base.
 * @prefix: the step's prefix.
 * @operands: its address and its size.
 *
 * Return: FALSE for operands that are not two numbers.
 */
static BOOL step_window(void *context, const char *prefix, const char *operands)
{
	struct VCHIQDevice *base = context;
	ULONG numbers[2];

	(void)prefix;
	if (!logic_numbers(operands, numbers, LOGIC_COUNT_OF(numbers)))
		return FALSE;
	base->window_base = numbers[0];
	base->window_size = numbers[1];
	return TRUE;
}

/**
 * print_hex() - Print a number of the step as hex.
 * @prefix: the step's prefix.
 * @name: the fact's name, with its dot.
 * @value: the number.
 */
static void print_hex(const char *prefix, const char *name, ULONG value)
{
	char key[LOGIC_KEY_TEXT];

	logic_key(key, prefix, "%s", name);
	kv_hex(key, value);
}

/**
 * step_parse() - Find the hardware in the tree, and print what was found.
 * @context: the device base.
 * @prefix: the step's prefix.
 * @operands: none.
 *
 * Return: FALSE for operands, or without a tree.
 */
static BOOL step_parse(void *context, const char *prefix, const char *operands)
{
	struct VCHIQDevice *base = context;
	struct ExecBase *SysBase = base->sysBase;

	if (operands != NULL || !served)
		return FALSE;
	const BOOL found = DevTreeParse(base) == 0;
	logic_print_flag(prefix, ".found", found);
	if (!found)
		return TRUE;

	print_hex(prefix, ".bell", (ULONG)base->bell);
	/* The number at the GIC, which is what gic400.library takes; -1 for a device that polls */
	print_hex(prefix, ".irq",
			  base->irq_interrupt.controller != NULL
				  ? (ULONG)CDT_GetGicNumber(OpenResource((CONST_STRPTR) "devicetree.resource"), &base->irq_interrupt)
				  : (ULONG)-1);
	print_hex(prefix, ".window_bus", base->window_bus);
	print_hex(prefix, ".reach.start", base->reach.start);
	print_hex(prefix, ".reach.end", base->reach.end);
	print_hex(prefix, ".data.start", base->platform.data.start);
	print_hex(prefix, ".data.end", base->platform.data.end);
	print_hex(prefix, ".vram.start", base->vram_start);
	print_hex(prefix, ".vram.end", base->vram_end);
	return TRUE;
}

/**
 * step_bulk() - Put a buffer through the checks of a transmit, and print its page list as entry.N.
 * @context: the device base, parsed.
 * @prefix: the step's prefix.
 * @operands: the buffer's address and size.
 *
 * Return: FALSE for operands that are not two numbers.
 */
static BOOL step_bulk(void *context, const char *prefix, const char *operands)
{
	static struct vchiq_ctx ctx;
	static ULONG words[PAGELIST_WORDS];
	const struct VCHIQDevice *base = context;
	struct vchiq_service *service = &ctx.services[0];
	ULONG buffer[2];

	if (!logic_numbers(operands, buffer, LOGIC_COUNT_OF(buffer)))
		return FALSE;
	ctx.platform = base->platform;
	ctx.uncached_start = base->vram_start;
	ctx.uncached_end = base->vram_end;
	service->state = VCHIQ_SVC_OPEN;

	const s32 error = check_bulk(&ctx, service, VCHIQ_BULK_TX, (APTR)buffer[0], buffer[1]);
	print_hex(prefix, ".error", (ULONG)error);
	if (error != 0)
		return TRUE;
	logic_print_flag(prefix, ".cache", needs_cache_ops(&ctx, buffer[0], buffer[1]));

	for (ULONG i = 0; i < PAGELIST_WORDS; i++)
		words[i] = 0;
	volatile struct vchiq_pagelist *list = (volatile struct vchiq_pagelist *)words;
	write_pagelist(&ctx, list, buffer[0], buffer[1], VCHIQ_PAGELIST_WRITE);
	print_hex(prefix, ".offset", le16(list->offset));
	for (ULONG i = 0; i < VCHIQ_PAGELIST_MAX_ENTRIES && list->addrs[i] != 0; i++)
	{
		char key[LOGIC_KEY_TEXT];
		logic_key(key, prefix, ".entry.%lu", (unsigned long)i);
		kv_hex(key, le32(list->addrs[i]));
	}
	return TRUE;
}

/**
 * print_state() - After each step: nothing but the balance of Forbid().
 * @context: the device base.
 * @prefix: the step's prefix.
 */
static void print_state(const void *context, const char *prefix)
{
	char key[LOGIC_KEY_TEXT];

	(void)context;
	logic_key(key, prefix, ".forbids");
	kv_num(key, logic_forbids());
}

static const struct LogicStep steps[] = {
    {"tree", step_tree},
    {"window", step_window},
    {"parse", step_parse},
    {"bulk", step_bulk},
};

static const struct LogicProgram program = {"tree", steps, LOGIC_COUNT_OF(steps), print_state};

/**
 * main() - Make each step.
 * @argc: the argument count.
 * @argv: the steps.
 *
 * Return: logic_main()'s.
 */
int main(int argc, char **argv)
{
	static struct VCHIQDevice device;

	device.sysBase = logic_exec();
	return logic_main(&program, &device, argc, argv);
}
