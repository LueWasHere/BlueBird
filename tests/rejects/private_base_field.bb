# error: private field
class A { priv hidden = 5 }
class B {
    init { super(A) }
    fn peek { return this.hidden }
}
print(B().peek())
