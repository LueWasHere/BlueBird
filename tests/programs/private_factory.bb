# out: 42
class Ticket {
    priv init(code) { priv this.code = code }
    pub fn issue(n) { return Ticket(n) }
    fn read { return this.code }
}
ticket = Ticket.issue(42)
print(ticket.read())
