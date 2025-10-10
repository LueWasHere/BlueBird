mut s = "A"
c1 = s              # copy
c2 = ref s          # reference

s = "B"
print(c1)           # "A"
print(c2)           # "B"

# Mutate through ref target
mut t = "X"
r = ref t
t = "Y"
print(r)            # "Y"

# Mutate with reference
@r = "Z"
print(r)            # "Z"