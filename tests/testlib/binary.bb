from testenv import temp_dir
from testenv import temp_path
from testenv import close_temp
from testenv import list_files
from testlib import write_binary_fixture
from testlib import read_binary_fixture
from testlib import assert_binary_fixture
from testlib import assert_equal
from testlib import expect_error

fixture = temp_dir()
root = temp_path(fixture)
write_binary_fixture(root + "/b.bin", bytes([0, 255, 10]))
write_binary_fixture(root + "/a.bin", bytes([]))
write_text(root + "/note", "ignored")
assert_equal(read_binary_fixture(root + "/b.bin", 3), bytes([0, 255, 10]), "round trip")
assert_binary_fixture(root + "/a.bin", bytes([]), 0)
assert_equal(join(list_files(root, ".bin"), ","), "a.bin,b.bin", "ordered discovery")
fn oversized() { read_binary_fixture(root + "/b.bin", 2) }
expect_error("TestError", oversized)
write_binary_fixture(root + "/b.bin", bytes([1]))
assert_binary_fixture(root + "/b.bin", bytes([1]), 1)
close_temp(fixture)
print("binary fixtures passed")
