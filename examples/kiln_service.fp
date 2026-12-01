// FirePot — Kiln OS Service Supervisor Example

record Service { name, port, active }

const MAX_RETRIES = 3

proc format_service(svc) {
    var status = "DOWN"
    if svc.active {
        status = "UP"
    }
    return svc.name + " :" + str(svc.port) + " [" + status + "]"
}

proc start_service(svc) {
    if !svc.active {
        svc.active = true
        println("  -> Started", svc.name, "on port", svc.port)
    }
}

var services = [
    Service { name: "kiln-init", port: 1001, active: true },
    Service { name: "kiln-netd", port: 2048, active: false },
    Service { name: "kiln-logd", port: 5140, active: true },
    Service { name: "kiln-vfsd", port: 7000, active: false }
]

println("=== Kiln OS Service Supervisor ===")
var active_count = 0
for svc in services {
    println("Checking", format_service(svc))
    if !svc.active {
        start_service(svc)
    }
    if svc.active {
        active_count += 1
    }
}

println("Active services:", active_count, "/", len(services))
assert(active_count == len(services), "all services should be active")
