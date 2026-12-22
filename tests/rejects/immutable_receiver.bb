# error: immutable instance
class C { x = 1; fn f { this.x = 2 } }
imut c = C()
c.f()
