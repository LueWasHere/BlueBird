def valid(code):
    total = 0
    for i in range(13):
        weight = 1 if i % 2 == 0 else 3
        total += int(code[i]) * weight
    return total % 10 == 0


codes = ["9780306406157", "9780306406158", "9780131103627", "9780131103628"]
for code in codes:
    if valid(code):
        print(code)
