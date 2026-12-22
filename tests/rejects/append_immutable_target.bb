# error: immutable binding
imut a = [1]
r = ref a
append(@r, 2)
