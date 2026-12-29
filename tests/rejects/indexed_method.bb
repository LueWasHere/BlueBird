# error: call the method on a local copy
class Box { x = 0; fn set() { this.x = 4 } }
cells = [Box()]
cells[0].set()
