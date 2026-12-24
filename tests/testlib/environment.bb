from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testenv import run_process

fixture = temp_dir()
path = temp_path(fixture)
print(path)
result = run_process(["python3", "-c", "import sys; sys.stdout.buffer.write(bytes([0,255])); sys.stderr.write(sys.argv[1]); sys.exit(7)", "a b;*"], path, 1000, 1024)
print(result["exit_code"], result["timed_out"], list(result["stdout"]), string(result["stderr"]))
result = run_process(["python3", "-c", "import os,sys; os.mkdir('n'); open('n/f','w').close(); os.symlink(sys.argv[1],'link')", "OUTSIDE_PATH"], path, 1000, 1024)
print(result["exit_code"])
bulk = run_process(["python3", "-c", "import sys; sys.stderr.buffer.write(bytes(90000)); sys.stdout.buffer.write(bytes(90000))"], path, 1000, 100000)
print(len(bulk["stdout"]), len(bulk["stderr"]))
timed = run_process(["python3", "-c", "import time; time.sleep(10)"], path, 50, 1024)
print(timed["timed_out"])
try { run_process(["python3", "-c", "print('oversized')"], path, 1000, 2) }
catch e: TestEnvError { print(e.type) }
run_process(["python3", "-c", "import os,sys; p=sys.argv[1]; os.rename(p,p+'.moved'); os.mkdir(p)", path], "", 1000, 1024)
try { temp_path(fixture) }
catch e: TestEnvError { print("ownership checked") }
run_process(["python3", "-c", "import os,sys; p=sys.argv[1]; os.rmdir(p); os.rename(p+'.moved',p)", path], "", 1000, 1024)
try { run_process(["/nonexistent/bluebird-test-command"], path, 1000, 1024) }
catch e: TestEnvError { print("spawn checked") }
close_temp(fixture)
close_temp(fixture)
try { temp_path(fixture) }
catch e: TestEnvError { print(e.type) }
orphan = temp_dir()
print(temp_path(orphan))
