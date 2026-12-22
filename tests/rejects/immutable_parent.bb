# error: immutable instance
class Base { x = 0; fn inc { this.x = this.x + 1 } }
class Sub { init { super(Base) } }
imut s = Sub()
s.inc()
