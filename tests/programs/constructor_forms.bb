# out: 1 2 3 4
class A
    init { this.x = 1 }
class B {
    init()
        this.x = 2
}
class C
    init(x: int32) -> none
        this.x = x
        return
class D { x = 4 }
print(A().x, B().x, C(3).x, D().x)
