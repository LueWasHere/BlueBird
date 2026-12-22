# Force collections with pending operands, receivers and escaped references.
class Worker
    init(text) { this.text = text }
    fn descend(n)
        held = [this.text, n]
        if n == 0 { throw SampleError(held[0] + "!") }
        return held[0] + this.descend(n - 1)

fn escape(label)
    saved = [label, "still here"]
    return ref saved

fn attempt(worker)
    local = escape("alias")
    try { worker.descend(8) }
    catch e: SampleError {
        return [e.message, local[0], local[1]]
    }

owner = Worker("alive")
for i in 0..5000
    last = attempt(owner)
    if last[0] != "alive!" { panic ValueError("lost exception") }
    if last[1] != "alias" { panic ValueError("lost reference") }
print(attempt(owner))
