# Arina4-software-model
Arina-4 Software Model is a reference software implementation of the Arina-4 CPU architecture. It provides an executable model of the ISA for software development, testing, and hardware verification against the Verilog implementation.

## Example: adding two numbers

The following program calculates `2 + 3` and leaves the result in the 4-bit accumulator (`AC`):

```text
12 50 13 20
```

Save these hexadecimal bytes, separated by whitespace, in a file such as `add.hex`. Each instruction in this example is one byte: the upper four bits select the opcode and the lower four bits specify the immediate value or register index.

| Address | Byte | Instruction | Effect |
|---------|------|-------------|--------|
| 0 | `12` | `LDI A, 2` | Load `2` into `AC`. |
| 1 | `50` | `MOV R0, A` | Copy `AC` (`2`) into `R0`. |
| 2 | `13` | `LDI A, 3` | Load `3` into `AC`. |
| 3 | `20` | `ADD A, R0` | Add `R0` (`2`) to `AC` (`3`), leaving `5` in `AC`. |

For example, `12` has opcode `1` (`LDI`) and immediate value `2`; `20` has opcode `2` (`ADD`) and register index `0` (`R0`).

Build the release version and run it with the program file:

```sh
bash scripts/build_all.sh release
./binaries/release/Arina4SoftwareModel.x64 -i add.hex
```

The expected result appears in the log:

```text
[Cpu] ADD result: AC=5, Z=false, C=false
```

`Z` is false because the result is not zero; `C` is false because the sum fits in four bits. The decoder currently supports only `LDI`, `MOV Rn, A`, and `ADD A, Rn`. It does not yet support `NOP` or a halt instruction. After these four instructions, the CPU reads a zero-filled ROM byte and reports `Instruction decode failed: 3` (`UnsupportedOpcode`). The CPU execution loop then stops, but the application keeps running until interrupted with `Ctrl+C`.

The instruction encoding follows the [Arina-4 ISA description](https://github.com/jwolak/Arina-4#2-instruction-encoding).

Memory requests and replies use `DataByteMessage` on the RAM and ROM bus topics. The JSON fields are `offset` (16-bit unsigned address), `value` (byte), `operation` (`0` for write, `1` for read), and `success` (boolean). Requests include all four fields; `success` is set by the controller in the reply. A successful read reply contains the byte in `value`. An out-of-range address or unsupported operation produces `success: false`.

The address field can represent the ISA's 12-bit addresses, but the currently configured RAM and ROM each contain 1024 bytes; addresses outside the configured memory return an error.
