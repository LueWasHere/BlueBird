# error: base not initialized
class A {}
class B { init { if false { super(A) } } }
B()
