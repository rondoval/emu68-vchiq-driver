# SPDX-License-Identifier: BSD-3-Clause
"""What vchiq.device takes from the device tree (devtree_parse.c under vamos), on the CM4's and a Pi 3's tree in
today's form and in the new one, and what it refuses; which bulk buffers it takes, and the addresses the VPU gets for
them (vchiq_bulk.c). The rules are those of the device tree contract
(emu68-driver-stack/docs/devicetree-contract.md, 5.2 and 5.6)."""
from __future__ import annotations

from pathlib import Path

import pytest

pytestmark = pytest.mark.logic

PROGRAM = "LogicTree"
OWN = Path(__file__).resolve().parents[1] / "trees"
BOARDS = ("cm4", "cm4-guest", "pi3-regions", "pi3-guest", "pi5", "pi5-guest")

CM4_WINDOW = "0x31c01000,0x54000"       # the first page-aligned block of the cma zone: its base + 4096
PI3_WINDOW = "0x39201000,0x54000"
NO_INTERRUPT = 0xFFFFFFFF
BAD_ADDRESS = 0xFFFFFFFB                # IOERR_BADADDRESS, -5
VRAM = "0x32100000,0x2000"              # a buffer in the CM4's RTG memory


@pytest.fixture(scope="session")
def blobs(tree_blobs) -> Path:
    """The boards' trees and the suite's own."""
    return tree_blobs(*BOARDS, *(path.stem for path in OWN.glob("*.dts")), own=OWN)


@pytest.fixture
def ask(logic_program, blobs):
    """What DevTreeParse() finds on a tree with this window, then what becomes of each buffer."""
    def run(tree: str, *buffers: str, window: str = CM4_WINDOW) -> list[dict[str, str]]:
        steps = logic_program(PROGRAM).run(f"tree=TREES:{tree}.dtb", f"window={window}", "parse",
                                           *(f"bulk={buffer}" for buffer in buffers), volumes={"TREES": blobs}).steps()
        assert all(step["forbids"] == "0" for step in steps), "Forbid/Permit left unbalanced"
        return steps[2:]
    return run


def numbers(step: dict[str, str], *names: str) -> tuple[int, ...]:
    return tuple(int(step[name], 16) for name in names)


def entries(step: dict[str, str]) -> list[int]:
    """The runs of pages in a page list."""
    found = []
    while f"entry.{len(found)}" in step:
        found.append(int(step[f"entry.{len(found)}"], 16))
    return found


@pytest.mark.parametrize("tree, end_of_ram", [("cm4", 0x79800000), ("cm4-guest", 0x78800000)])
def test_the_cm4_reads_the_same_on_either_form_of_the_tree(ask, tree, end_of_ram):
    """The VPU itself sees 1 GiB, 0xc0000000 higher; its bulks reach all of the RAM, whose end depends on the Emu68."""
    (step,) = ask(tree)
    assert step["found"] == "yes"
    assert numbers(step, "bell", "irq", "window_bus") == (0xF200B840, 66, 0xF1C01000)
    assert numbers(step, "reach.start", "reach.end") == (0x01000000, 0x40000000)
    assert numbers(step, "data.start", "data.end") == (0x01000000, end_of_ram)
    assert numbers(step, "vram.start", "vram.end") == (0x32000000, 0x34000000)


@pytest.mark.parametrize("tree", ["pi3-regions", "pi3-guest"])
def test_a_pi_3_polls_and_its_bulks_reach_what_the_vpu_does(ask, tree):
    """Its window and its RTG memory lie above the end of /memory."""
    (step,) = ask(tree, window=PI3_WINDOW)
    assert step["found"] == "yes"
    assert numbers(step, "bell", "irq", "window_bus") == (0xF200B840, NO_INTERRUPT, 0xF9201000)
    assert numbers(step, "reach.start", "reach.end") == (0x01000000, 0x3A600000)
    assert numbers(step, "data.start", "data.end") == (0x01000000, 0x3A600000)
    assert numbers(step, "vram.start", "vram.end") == (0x39600000, 0x3A600000)


@pytest.mark.parametrize("tree", ["pi5", "pi5-guest", "reserved", "no-interrupt", "no-dma", "dma-reserved",
                                  "past-36-bits", "across-36-bits"])
def test_hardware_the_device_cannot_use_is_refused(ask, tree):
    """No VCHIQ (a Pi 5); a node Emu68 keeps, or without an interrupt; no DMA controller to say where the bulks
    reach, or one Emu68 keeps; RAM whose bus address a page list has no room for, all of it or only its end."""
    assert ask(tree)[0]["found"] == "no"


def test_a_window_the_vpu_cannot_see_is_refused(ask):
    """Above 1 GiB, where only the bulks reach."""
    assert ask("cm4-guest", window="0x40001000,0x54000")[0]["found"] == "no"


@pytest.mark.parametrize("tree", ["cm4", "cm4-guest"])
def test_a_36_bit_page_list_names_the_pages_of_the_ram(ask, tree):
    """Address bits 12 to 35 in bits 8 to 31, the number of pages less one below: 256 at most in one entry."""
    _, small, large, last = ask(tree, "0x48000010,0x2000", "0x02000000,0x101000", "0x787ff000,0x1000")
    assert (small["offset"], entries(small)) == ("0x00000010", [0x04800002])
    assert entries(large) == [0x002000FF, 0x00210000]
    assert entries(last) == [0x0787FF00]
    assert [step["cache"] for step in (small, large, last)] == ["yes"] * 3


@pytest.mark.parametrize("tree", ["pi3-regions", "pi3-guest"])
def test_a_32_bit_page_list_names_bus_addresses(ask, tree):
    """The page's bus address, with up to 4096 pages in one entry."""
    _, small, large = ask(tree, "0x02000010,0x2000", "0x02000000,0x1001000", window=PI3_WINDOW)
    assert (small["offset"], entries(small)) == ("0x00000010", [0xC2000002])
    assert entries(large) == [0xC2000FFF, 0xC3000000]


@pytest.mark.parametrize("tree, window, over_the_end", [
    ("cm4", CM4_WINDOW, "0x797ff000,0x1001"), ("cm4-guest", CM4_WINDOW, "0x787ff000,0x1001"),
    ("pi3-regions", PI3_WINDOW, "0x3a5ff000,0x1001"), ("pi3-guest", PI3_WINDOW, "0x3a5ff000,0x1001"),
])
def test_a_buffer_outside_the_ram_is_refused(ask, tree, window, over_the_end):
    """Chip RAM, Zorro II space, the end of the first 16 MiB, past the end of the RAM, and the registers."""
    _, *steps = ask(tree, "0x00010000,0x1000", "0x00200000,0x1000", "0x00fff000,0x1001", over_the_end,
                    "0xf2000000,0x1000", window=window)
    assert [numbers(step, "error") for step in steps] == [(BAD_ADDRESS,)] * 5


def test_each_address_takes_the_offset_of_its_own_bus(ask):
    """A made-up tree: the VPU sees the RAM 0x80000000 higher, the DMA engine 0x4_00000000 higher."""
    found, bulk = ask("moved", "0x02000000,0x1000")
    assert numbers(found, "window_bus") == (0xB1C01000,)
    assert entries(bulk) == [0x40200000]


def test_the_range_that_holds_the_window_and_fits_the_page_list_counts(ask):
    """A made-up tree: the VPU has the window in its second range; the DMA engine's first one is past 36 bits."""
    found, bulk, below = ask("several-ranges", "0x22000000,0x1000", "0x02000000,0x1000")
    assert numbers(found, "window_bus", "reach.start", "reach.end") == (0xF1C01000, 0x20000000, 0x40000000)
    assert numbers(found, "data.start", "data.end") == (0x01000000, 0x78800000)
    assert (entries(bulk), entries(below)) == ([0x42200000], [0x40200000])


@pytest.mark.parametrize("tree, cache", [
    ("cm4", "no"),              # an old Emu68 does not say; its builds map it write-through
    ("cm4-guest", "no"),        # write-through
    ("rtg-uncached", "no"),
    ("rtg-unknown", "yes"),     # no "emu68,cache": as cached as other RAM
    ("no-rtg", "yes"),          # no such region: ordinary RAM
])
def test_rtg_memory_goes_without_cache_care_only_if_the_tree_says_how_it_is_mapped(ask, tree, cache):
    found, inside, across = ask(tree, VRAM, "0x33fff000,0x2000")
    assert found["found"] == "yes"
    assert inside["cache"] == cache
    assert across["cache"] == "yes"     # half of it is other memory


def test_without_a_known_mapping_no_range_is_reported(ask):
    """vi_UncachedStart and -End, which the device's clients go by."""
    for tree in ("rtg-unknown", "no-rtg"):
        assert numbers(ask(tree)[0], "vram.start", "vram.end") == (0, 0)
