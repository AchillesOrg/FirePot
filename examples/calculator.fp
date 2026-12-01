// FirePot — Expression & Operations Calculator

record CalcResult { expr, value }

proc calc(op, a, b) {
    if op == "+" { return a + b }
    if op == "-" { return a - b }
    if op == "*" { return a * b }
    if op == "/" {
        assert(b != 0, "division by zero")
        return a / b
    }
    if op == "%" { return a % b }
    if op == "&" { return a & b }
    if op == "|" { return a | b }
    if op == "^" { return a ^ b }
    if op == "<<" { return a << b }
    if op == ">>" { return a >> b }
    assert(false, "unknown operator: " + op)
}

proc pow_int(base, exp) {
    var result = 1
    for i in 0..exp {
        result *= base
    }
    return result
}

proc factorial(n) {
    if n <= 1 { return 1 }
    return n * factorial(n - 1)
}

var history = []

proc record_calc(label, val) {
    var entry = CalcResult { expr: label, value: val }
    push(history, entry)
    return val
}

println("=== FirePot Calculator ===")
var r1 = record_calc("42 + 58", calc("+", 42, 58))
var r2 = record_calc("100 - 37", calc("-", 100, 37))
var r3 = record_calc("12 * 12", calc("*", 12, 12))
var r4 = record_calc("144 / 9", calc("/", 144, 9))
var r5 = record_calc("2^10", pow_int(2, 10))
var r6 = record_calc("6!", factorial(6))
var r7 = record_calc("0xF0 | 0x0A", calc("|", 0xF0, 0x0A))
var r8 = record_calc("1.5 * 4.0", calc("*", 1.5, 4.0))

for item in history {
    println(" ", item.expr, "=", item.value)
}

assert(r1 == 100)
assert(r2 == 63)
assert(r3 == 144)
assert(r4 == 16)
assert(r5 == 1024)
assert(r6 == 720)
assert(r7 == 0xFA)
assert(r8 == 6.0)
println("Calculator verified (" + str(len(history)) + " operations).")
