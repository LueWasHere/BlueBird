# out: {answer} = 42
# out: # literal inside string
data = {"values": [6, 7]}
print(f"{{answer}} = {data['values'][0] * data['values'][1]}")
print("# literal inside string") # another comment
