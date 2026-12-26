/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * devtree_parse.c - what the device tree says about the VCHIQ hardware.
 *
 *   the vchiq node             the doorbell block: compatible (the SoC), reg,
 *                              interrupts (a GIC SPI on the BCM2711 only), and
 *                              the memory the VPU addresses itself: the window,
 *                              and on the BCM2836/7 the bulk buffers
 *   the DMA controller's node  the memory of the bulk buffers on the BCM2711,
 *                              whose VPU moves them with an engine of its own
 *   the RTG card's memory      optional: bulk buffers there need no cache
 *                              maintenance if Emu68 says how it is mapped
 *   the clock                  what the waits and the timings read (timing.h)
 *
 * The window itself is a block of cma.resource, taken in vchiq_link.c: here it
 * only gets its address on the VPU's side.
 */
#include <device.h> /* first: __NOLIBBASE__ for the proto headers below */

#ifdef __INTELLISENSE__
#include <clib/devicetree_protos.h>
#else
#include <proto/devicetree.h>
#endif

#include <devtree.h>
#include <errors.h>

#define DMA40_COMPATIBLE "brcm,bcm2711-dma" /* the BCM2711's DMA controller with 40-bit addresses */
#define RTG_MEMORY_COMPATIBLE "emu68,rtg-memory"

#define BUS_ADDRESS_BITS 32u         /* a message, the init tag and a 32-bit page list name an address in so many */
#define PAGELIST_ADDRESS_BITS_36 36u /* and so many a 36-bit page list */

/**
 * find_vchiq_node() - Find the doorbell block's node, of an SoC the core runs on.
 * @DeviceTreeBase: devicetree.resource
 * @platform: gets the SoC part; the data window is cleared for the caller to fill
 *
 * Return: the node, or NULL, @platform untouched, if there is none that a driver may take.
 */
static APTR find_vchiq_node(APTR DeviceTreeBase, struct vchiq_platform *platform)
{
	static const struct
	{
		const char *compatible;
		u8 addr36;
		u8 doorbell_gic;
	} socs[] = {
	    {VCHIQ_COMPATIBLE_BCM2711, 1, 1},
	    {VCHIQ_COMPATIBLE_BCM2836, 0, 0},
	};

	for (u32 i = 0; i < sizeof(socs) / sizeof(socs[0]); i++)
	{
		APTR node = DT_FindCompatible(DeviceTreeBase, NULL, (CONST_STRPTR)socs[i].compatible, DT_STATUS_OKAY);
		if (node != NULL)
		{
			*platform = (struct vchiq_platform){.addr36 = socs[i].addr36, .doorbell_gic = socs[i].doorbell_gic};
			return node;
		}
	}
	return NULL;
}

/**
 * find_reach() - Find the range of memory a device reaches that contains the shared window.
 * @base: the device base, the window taken
 * @DeviceTreeBase: devicetree.resource
 * @node: the device's node
 * @address_bits: how many bits of a bus address the protocol has room for
 * @reach: gets the memory and the offset to its bus addresses; unchanged on failure
 *
 * A range with a longer bus address anywhere in it does not count, as bulk buffers can be in all of it.
 *
 * Return: FALSE if the device has no such range.
 */
static BOOL find_reach(const struct VCHIQDevice *base, APTR DeviceTreeBase, APTR node, u32 address_bits,
                       struct dt_dma_window *reach)
{
	struct dt_dma_window found;
	for (u32 index = 0; DT_GetDmaWindow(DeviceTreeBase, node, index, &found); index++)
	{
		const BOOL inside = base->window_base >= found.start && base->window_base < found.end &&
		                    base->window_size <= found.end - base->window_base;
		const bus_addr_t last = found.end - 1u + found.offset;
		if (inside && (last >> address_bits) == 0)
		{
			*reach = found;
			return TRUE;
		}
	}
	return FALSE;
}

/**
 * find_dma() - Find what the VPU reaches: the memory it addresses itself, and that of the bulk buffers.
 * @base: the device base, the window taken; fills reach, window_bus and the platform's data window
 * @DeviceTreeBase: devicetree.resource
 * @node: the vchiq node
 *
 * With 36-bit page lists the VPU moves a bulk with a channel of the DMA controller that has 40-bit addresses.
 * That one sits on another bus than the vchiq node, so its own node says what it reaches.
 *
 * Return: FALSE (logged) if one of the two does not reach the window.
 */
static BOOL find_dma(struct VCHIQDevice *base, APTR DeviceTreeBase, APTR node)
{
	struct vchiq_platform *platform = &base->platform;
	if (!find_reach(base, DeviceTreeBase, node, BUS_ADDRESS_BITS, &base->reach))
	{
		Kprintf("[vchiq] %s: the VPU cannot reach the window at %08lx\n", __func__, base->window_base);
		return FALSE;
	}
	base->window_bus = (u32)(base->window_base + base->reach.offset);

	platform->data = base->reach;
	if (!platform->addr36)
		return TRUE;
	APTR dma = DT_FindCompatible(DeviceTreeBase, NULL, (CONST_STRPTR)DMA40_COMPATIBLE, DT_STATUS_OKAY);
	if (!find_reach(base, DeviceTreeBase, dma, PAGELIST_ADDRESS_BITS_36, &platform->data))
	{
		Kprintf("[vchiq] %s: no " DMA40_COMPATIBLE " that reaches the RAM\n", __func__);
		return FALSE;
	}
	return TRUE;
}

/**
 * find_vram() - Find the RTG card's memory, if bulk buffers there need no cache maintenance.
 * @base: the device base; fills vram_start and vram_end, 0 and 0 if they do or there is no such memory
 * @DeviceTreeBase: devicetree.resource
 */
static void find_vram(struct VCHIQDevice *base, APTR DeviceTreeBase)
{
	struct dt_memory_region vram;
	base->vram_start = 0;
	base->vram_end = 0;
	if (!DT_GetMemoryRegion(DeviceTreeBase, (CONST_STRPTR)RTG_MEMORY_COMPATIBLE, &vram))
		return;
	if (vram.cache == DT_CACHE_UNKNOWN)
	{
		Kprintf("[vchiq] %s: the RTG memory's mapping is unknown: treated as cached\n", __func__);
		return;
	}
	base->vram_start = vram.base;
	base->vram_end = vram.base + vram.size;
}

/**
 * DevTreeParse() - Fill the hardware fields of @base.
 * @base: the device base; the window, taken already, gets its VPU address
 *
 * Sets the clock, the doorbell address, interrupt (-1: the device polls), the window's bus address, the memory
 * the VPU and its bulks reach, and the optional VRAM range.
 *
 * Return: 0, or ENODEV with the reason logged.
 */
u32 DevTreeParse(struct VCHIQDevice *base)
{
	struct ExecBase *SysBase = base->sysBase;
	APTR DeviceTreeBase = OpenResource((CONST_STRPTR) "devicetree.resource");
	if (DeviceTreeBase == NULL)
	{
		Kprintf("[vchiq] %s: no devicetree.resource\n", __func__);
		return ENODEV;
	}

	if (!DT_GetClock(DeviceTreeBase, &base->clock))
	{
		Kprintf("[vchiq] %s: no clock in the device tree\n", __func__);
		return ENODEV;
	}

	APTR node = find_vchiq_node(DeviceTreeBase, &base->platform);
	if (node == NULL)
	{
		Kprintf("[vchiq] %s: no free vchiq node of a supported SoC\n", __func__);
		return ENODEV;
	}
	BOOL doorbell_gic = base->platform.doorbell_gic;
	base->bell = DT_GetBaseAddressVirtual(DeviceTreeBase, node, 0);
	/* Without an interrupt the device polls */
	if (!doorbell_gic || !DT_ResolveInterrupt(DeviceTreeBase, node, 0, &base->irq_interrupt))
		base->irq_interrupt.controller = NULL;
	if (base->bell == NULL || (doorbell_gic && base->irq_interrupt.controller == NULL))
	{
		Kprintf("[vchiq] %s: the vchiq node has no usable reg or interrupts\n", __func__);
		return ENODEV;
	}

	if (!find_dma(base, DeviceTreeBase, node))
		return ENODEV;
	find_vram(base, DeviceTreeBase);
	return 0;
}
