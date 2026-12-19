# Arina4-software-model
Arina-4 Software Model is a reference software implementation of the Arina-4 CPU architecture. It provides an executable model of the ISA for software development, testing, and hardware verification against the Verilog implementation.

Memory requests and replies use `DataByteMessage` on the RAM and ROM bus topics. The JSON fields are `offset` (16-bit unsigned address), `value` (byte), `operation` (`0` for write, `1` for read), and `success` (boolean). Requests include all four fields; `success` is set by the controller in the reply. A successful read reply contains the byte in `value`. An out-of-range address or unsupported operation produces `success: false`.

The address field can represent the ISA's 12-bit addresses, but the currently configured RAM and ROM each contain 1024 bytes; addresses outside the configured memory return an error.
