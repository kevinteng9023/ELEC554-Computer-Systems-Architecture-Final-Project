# GIM linear instruction encoding

The lecture defines the seven operation names and operand roles. This implementation uses a project-specific 32-bit encoding in the RISC-V custom-0 space. All words use opcode `0x0b` in bits 6 through 0. Each instruction advances the PC by four bytes on successful straight-line execution.

| funct3 | Assembly example | Operation |
|---:|---|---|
| 0 | `mld w1, 0(x10)` | Read a row-major matrix from memory into W1. |
| 1 | `mst w2, 0(x15)` | Write W2 to memory in row-major order. |
| 2 | `vld tv1, 0(x11)` | Read a three-element vector into any edge bank. |
| 3 | `vst bv1, 0(x14)` | Write a three-element vector from any edge bank. |
| 4 | `mmpy rv1, w1, tv1` | RV[r] is the dot product of row r of W and TV. |
| 5 | `mmpyt bv1, w1, lv1` | BV[c] is the dot product of column c of W and LV. |
| 6 | `outprod w2, tv1, lv1` | W2[r,c] = LV[r] × TV[c]. |
| 7 | Reserved | Illegal instruction. |

## Memory forms

| Bits | Meaning |
|---|---|
| 31 to 20 | Signed 12-bit byte offset from −2048 to 2047 |
| 19 to 15 | Live scalar base register x0 through x31 |
| 14 to 12 | funct3 |
| 11 to 7 | Matrix or edge register selector for both loads and stores |
| 6 to 0 | 0001011 |

An omitted offset defaults to zero. The effective address is the low 32 bits of base plus the sign-extended offset. All transfers are little-endian and require natural alignment of the element. A single transfer cannot cross the end of the 32-bit address space.

For matrices, bits 3 through 0 of the selector hold the slot. Bit 4 selects signed 32-bit elements when set. The default `w1` view transfers nine signed 16-bit elements (18 bytes). The `w1.w` view transfers nine signed 32-bit elements (36 bytes). Both views refer to the same internal matrix. Use `mst w2.w, 0(x15)` to preserve a large outer product. A narrow store checks all elements before writing and traps if any value would be lost.

For vectors, bits 4 and 3 select the bank and bits 2 through 0 select the slot. `vld` and `vst` support each bank.

| Bank code | Prefix | Direction | Signed element width | Bytes per transfer |
|---:|---|---|---:|---:|
| 0 | tv | Top | 16 | 6 |
| 1 | rv | Right | 64 | 24 |
| 2 | lv | Left | 16 | 6 |
| 3 | bv | Bottom | 64 | 24 |

## Arithmetic forms

Bits 31 through 25 are zero. Bits 24 through 20 select the second source. Bits 19 through 15 select the first source and bits 11 through 7 select the destination. The opcode determines the banks. Each of these three fields contains only a slot number. The machine word `0x0010c08b` selects `mmpy rv1, w1, tv1`. The pinned binary decoder uses the unsigned constraint `func7 < 1` so the generated dispatch checks the reserved high bits for each arithmetic opcode.

Each bank, including W, provides a constant zero slot and two writable slots. Writes to slot zero are discarded. A read from an unwritten nonzero slot traps. The internal weight cells hold signed 32-bit values and dot products use 64-bit sums. Each operation starts with fresh sums. The forward operation reduces across columns and the transpose operation reduces across rows. An outer product replaces only the selected weight slot.

| Trap cause | Trigger |
|---:|---|
| 2 | Reserved encoding, invalid slot, uninitialized source or lossy matrix store |
| 4 or 6 | Misaligned load or store |
| 5 or 7 | Load or store extending beyond the last address |

## Compiler mapping

The original compiler emits `mld`, `vld`, `mmpy` and `vst` for a batch of forward matrix-vector products. x10 points to W, x11 to X and x12 to Y. For input index i the offsets are 6i input bytes and 24i output bytes. The separate linear assembly example also uses x13 for LV, x14 for BV and x15 for W2. These scalar registers hold addresses. PE selectors never overwrite the scalar register file.

The mixed ELF harness packs its three output buffers consecutively to check all 66 bytes in one scalar loop. The direct C++ runner places them at separate aligned addresses. Both use the same register roles, instruction words and expected values.
