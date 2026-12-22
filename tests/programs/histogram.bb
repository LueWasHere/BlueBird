# out: red=3
# out: blue=2
# out: gold=0
counts = {"red": 0, "blue": 0, "gold": 0}
for color in ["red", "blue", "red", "red", "blue"]
    counts[color] = counts[color] + 1
for color in counts
    print(f"{color}={counts[color]}")
