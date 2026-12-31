# error: duplicate catch
try { throw KeyError("x") } catch a: KeyError {} catch b: KeyError {}
