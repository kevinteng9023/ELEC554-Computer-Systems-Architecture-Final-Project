"""Independent matrix definitions. This module has no dependency on the PE array."""

from math import fsum, isclose


def reference(W, x, delta):
    """Calculate the forward product, backward projection and weight gradient."""
    def dot(a, b):
        if len(a) != len(b):
            raise ValueError("Incompatible dot product lengths")
        return fsum(float(u) * float(v) for u, v in zip(a, b))

    if not W or not x or len(W) != len(delta) or any(len(r) != len(x) for r in W):
        raise ValueError("Expected W[m,n], x[n] and delta[m]")
    y = [dot(row, x) for row in W]
    g = [dot(column, delta) for column in zip(*W)]
    G = [[float(d) * float(xj) for xj in x] for d in delta]
    return y, g, G


def check(actual, expected, name):
    """Check shape and each scalar. Also run when Python optimizations are enabled."""
    if isinstance(expected, (list, tuple)):
        if not isinstance(actual, (list, tuple)) or len(actual) != len(expected):
            raise AssertionError(f"{name} has an unexpected shape")
        for i, (a, b) in enumerate(zip(actual, expected)):
            check(a, b, f"{name}[{i}]")
    elif not isclose(actual, expected, rel_tol=1e-10, abs_tol=1e-10):
        raise AssertionError(f"{name}: got {actual}, expected {expected}")
