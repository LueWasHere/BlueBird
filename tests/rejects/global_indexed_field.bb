# error: local copy back with global
class Box { x = 0 }
cells = [Box()]
fn update() { cells[0].x = 4 }
