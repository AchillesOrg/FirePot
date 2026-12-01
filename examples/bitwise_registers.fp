// FirePot — Hardware Register & Bitwise Manipulation Demo for Kiln OS

const FLAG_ENABLE  = 0x01
const FLAG_IRQ     = 0x02
const FLAG_DMA     = 0x04
const FLAG_ERR     = 0x80
const MODE_SHIFT   = 3
const MODE_MASK    = 0x03 << MODE_SHIFT

proc set_bits(reg, mask) {
    return reg | mask
}

proc clear_bits(reg, mask) {
    return reg & (~mask)
}

proc toggle_bits(reg, mask) {
    return reg ^ mask
}

proc get_mode(reg) {
    return (reg & MODE_MASK) >> MODE_SHIFT
}

var ctrl = 0x00
ctrl = set_bits(ctrl, FLAG_ENABLE | FLAG_IRQ)
ctrl = set_bits(ctrl, 2 << MODE_SHIFT)

println("Control register (hex):", hex(ctrl))
println("Control register (bin):", bin(ctrl))
println("Active mode:", get_mode(ctrl))

// Toggle DMA on and clear IRQ
ctrl = toggle_bits(ctrl, FLAG_DMA)
ctrl = clear_bits(ctrl, FLAG_IRQ)
println("Updated register:", hex(ctrl), bin(ctrl))

// Pack two bytes into a 16-bit word
var hi = byte(0xAB)
var lo = byte(0xCD)
var word16 = (hi << 8) | lo
println("Packed 16-bit word:", hex(word16))

assert(get_mode(ctrl) == 2, "mode should be 2")
assert((ctrl & FLAG_DMA) != 0, "DMA flag should be set")
assert((ctrl & FLAG_IRQ) == 0, "IRQ flag should be cleared")
assert(word16 == 0xABCD, "packed word mismatch")
println("All register checks passed.")
