"""Exact transfer-function equivalence for owned linear DSP models.

Inputs are explicit coefficients in ascending powers of z**-1, not binaries.
Equality is algebraic under zero initial state; it does not establish internal
stability, floating-point parity, or equality of nonlinear implementations.
"""
from fractions import Fraction
import math

MAX_TAPS = 64


def _coefficients(values):
    if not isinstance(values, (tuple, list)) or not 1 <= len(values) <= MAX_TAPS:
        raise ValueError('expected 1..64 coefficients')
    result = []
    for value in values:
        if type(value) not in (int, float) or (type(value) is int and abs(value) > 2**53):
            raise ValueError('expected bounded numeric coefficients')
        if not math.isfinite(value):
            raise ValueError('coefficient must be finite')
        result.append(Fraction(value))
    return result


def _multiply(left, right):
    result = [Fraction(0)] * (len(left) + len(right) - 1)
    for i, a in enumerate(left):
        for j, b in enumerate(right):
            result[i+j] += a*b
    return result


def compare_transfer(left_b, left_a, right_b, right_a):
    """Prove or disprove exact rational-function equality by cross products."""
    b1, a1, b2, a2 = map(_coefficients, (left_b, left_a, right_b, right_a))
    if not a1[0] or not a2[0]:
        raise ValueError('leading denominator coefficient must be nonzero')
    p, q = _multiply(b1, a2), _multiply(b2, a1)
    n = max(len(p), len(q))
    p += [Fraction(0)] * (n-len(p))
    q += [Fraction(0)] * (n-len(q))
    difference = next((i for i, (x,y) in enumerate(zip(p,q)) if x != y), None)
    return {'schema':'skell.dsp-transfer-proof.v1',
            'equal':difference is None, 'first_differing_power':difference,
            'compared_coefficients':n,
            'scope':'exact rational transfer equality; zero initial state; not floating-point or stability proof'}
