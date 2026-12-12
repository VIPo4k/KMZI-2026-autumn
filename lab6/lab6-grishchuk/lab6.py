import math
from fractions import Fraction
from pathlib import Path

import matplotlib.pyplot as plt
import numpy as np
from qiskit import QuantumCircuit, transpile
from qiskit.circuit.library import QFT, UnitaryGate
from qiskit.quantum_info import Statevector, partial_trace
from qiskit_aer import AerSimulator

OUT = Path(__file__).resolve().parent / "figures"
N_VARIANT = 15
A_VARIANT = 14
DEUTSCH_FOCUS = 2


def twobit_function(case):
    oracle = QuantumCircuit(2, name=f"f{case}")
    if case in (2, 3):
        oracle.cx(0, 1)
    if case in (3, 4):
        oracle.x(1)
    return oracle


def kind_of(case):
    return "постоянная" if case in (1, 4) else "сбалансированная"


def deutsch_circuit(oracle, prepare_target=True, first_h=True):
    qc = QuantumCircuit(2, 1)
    if prepare_target:
        qc.x(1)
    qc.h(1)
    if first_h:
        qc.h(0)
    qc.append(oracle.to_gate(), [0, 1])
    qc.h(0)
    qc.measure(0, 0)
    return qc


def run_counts(qc, shots, seed=1):
    sim = AerSimulator()
    job = sim.run(transpile(qc, sim), shots=shots, seed_simulator=seed)
    return job.result().get_counts()


def decide_bit(qc, shots=1024, seed=1):
    counts = run_counts(qc, shots, seed)
    ones = sum(v for k, v in counts.items() if k[-1] == "1")
    return "сбалансированная" if ones > shots / 2 else "постоянная"


def deutsch_decide(oracle):
    gate = oracle.to_gate()
    qc = QuantumCircuit(2, 1)
    qc.x(1)
    qc.h([0, 1])
    qc.append(gate, [0, 1])
    qc.h(0)
    qc.measure(0, 0)
    calls = sum(1 for inst in qc.data if inst.operation.name == gate.name)
    assert calls == 1
    return decide_bit(qc)


def state_after_oracle(oracle):
    qc = QuantumCircuit(2)
    qc.x(1)
    qc.h([0, 1])
    qc.compose(oracle, inplace=True)
    rho = partial_trace(Statevector.from_instruction(qc), [1])
    plus = np.array([1, 1]) / math.sqrt(2)
    minus = np.array([1, -1]) / math.sqrt(2)
    fidelity_plus = float(np.real(plus.conj() @ rho.data @ plus))
    fidelity_minus = float(np.real(minus.conj() @ rho.data @ minus))
    return fidelity_plus, fidelity_minus


def task_deutsch():
    print("\n== Задание 1. Дойч ==")
    print(f"Вариант 2: фокус на оракуле case={DEUTSCH_FOCUS} (сбалансированная f(x)=x).")
    focus = twobit_function(DEUTSCH_FOCUS)
    got = decide_bit(deutsch_circuit(focus))
    assert got == kind_of(DEUTSCH_FOCUS)
    plus, minus = state_after_oracle(focus)
    assert minus > 0.99
    print(f"функция {DEUTSCH_FOCUS}: {got}, |+>={plus:.3f}, |->={minus:.3f}")

    print("Проверка всех 4 оракулов:")
    for case in (1, 2, 3, 4):
        oracle = twobit_function(case)
        got = decide_bit(deutsch_circuit(oracle))
        assert got == kind_of(case)
        plus, minus = state_after_oracle(oracle)
        if case in (1, 4):
            assert plus > 0.99
        else:
            assert minus > 0.99
        print(f"функция {case}: {got}, |+>={plus:.3f}, |->={minus:.3f}")
    print("Единица на первом кубите: оракул сбалансированной функции оставляет управляющий кубит в |->, последний H даёт |1>.")

    print("функция | без X на цели | без первого H")
    for case in (1, 2, 3, 4):
        oracle = twobit_function(case)
        no_x = decide_bit(deutsch_circuit(oracle, prepare_target=False))
        no_h = decide_bit(deutsch_circuit(oracle, first_h=False))
        print(f"{case}: верно {kind_of(case)}; без X -> {no_x}; без H -> {no_h}")

    rng = np.random.default_rng(2)
    for case in rng.integers(1, 5, size=100):
        assert deutsch_decide(twobit_function(int(case))) == kind_of(int(case))
    print("deutsch_decide: 4 функции и 100 случайных выборов совпали, оракул вызывается один раз.")


def truth_kind(values):
    ones = sum(values)
    if ones == 0 or ones == len(values):
        return "постоянная"
    if ones * 2 == len(values):
        return "сбалансированная"
    return "другая"


def dj_from_truth_table(values):
    n = int(round(math.log2(len(values))))
    qc = QuantumCircuit(n + 1)
    for x, bit in enumerate(values):
        if not bit:
            continue
        for i in range(n):
            if ((x >> i) & 1) == 0:
                qc.x(i)
        qc.mcx(list(range(n)), n)
        for i in range(n):
            if ((x >> i) & 1) == 0:
                qc.x(i)
    return qc


def dj_answer(oracle_qc, n, shots=1024, seed=1):
    qc = QuantumCircuit(n + 1, n)
    qc.x(n)
    qc.h(range(n + 1))
    qc.compose(oracle_qc, inplace=True)
    qc.h(range(n))
    qc.measure(range(n), range(n))
    counts = run_counts(qc, shots, seed)
    zeros = counts.get("0" * n, 0)
    return "постоянная" if zeros > shots * 0.7 else "сбалансированная", zeros / shots


def random_balanced(rng, n):
    values = np.zeros(2**n, dtype=int)
    pick = rng.choice(2**n, size=2 ** (n - 1), replace=False)
    values[pick] = 1
    return values


def zero_probability(values):
    signed = sum((-1) ** int(bit) for bit in values)
    return (signed / len(values)) ** 2


def binomial(a, b):
    if b < 0 or b > a:
        return 0
    return math.comb(a, b)


def p_err(n, q):
    half = 2 ** (n - 1)
    return 2 * binomial(half, q) / binomial(2**n, q)


def task_dj():
    print("\n== Задание 2. Дойч–Йожа (акцент n=3) ==")
    rng = np.random.default_rng(2)
    for n in (2, 3, 4):
        for _ in range(50):
            const = np.full(2**n, int(rng.integers(0, 2)))
            got, _ = dj_answer(dj_from_truth_table(const), n, shots=128)
            assert got == "постоянная"
            bal = random_balanced(rng, n)
            got, _ = dj_answer(dj_from_truth_table(bal), n, shots=128)
            assert got == "сбалансированная"
        print(f"n={n}: 50 постоянных и 50 сбалансированных совпали")

    print("n=3, функции вне условия:")
    for ones in (1, 2, 3):
        values = np.zeros(8, dtype=int)
        values[:ones] = 1
        theory = zero_probability(values)
        _, freq = dj_answer(dj_from_truth_table(values), 3, shots=20000, seed=ones)
        print(f"единиц {ones}: теория {theory:.4f}, частота нулей {freq:.4f}")
        assert abs(theory - freq) < 0.02

    rows = []
    for n in range(2, 8):
        values = random_balanced(rng, n) if rng.integers(0, 2) else np.zeros(2**n, dtype=int)
        oracle = dj_from_truth_table(values)
        qc = QuantumCircuit(n + 1, n)
        qc.x(n)
        qc.h(range(n + 1))
        qc.compose(oracle, inplace=True)
        qc.h(range(n))
        compiled = transpile(qc, AerSimulator(), optimization_level=1)
        got, _ = dj_answer(oracle, n, shots=256, seed=n)
        assert got == truth_kind(values)
        classic = 2 ** (n - 1) + 1
        rows.append((n, compiled.num_qubits, compiled.depth(), classic))
        print(f"n={n}: кубиты {compiled.num_qubits}, глубина {compiled.depth()}, классика в худшем случае {classic}")

    samples = 2000
    errors = 0
    for _ in range(samples):
        values = random_balanced(rng, 3)
        chosen = rng.choice(8, size=3, replace=False)
        if len(set(values[i] for i in chosen)) == 1:
            errors += 1
    print(f"Монте-Карло n=3 q=3: {errors / samples:.4f}, формула {p_err(3, 3):.4f}")

    xs = list(range(2, 8))
    quantum = [1] * len(xs)
    deterministic = [2 ** (n - 1) + 1 for n in xs]
    probabilistic = []
    for n in xs:
        q = 1
        while p_err(n, q) > 0.01:
            q += 1
        probabilistic.append(q)
        print(f"n={n}: минимальное q при P_err<=0.01 равно {q}")
    plt.figure(figsize=(7, 4))
    plt.plot(xs, deterministic, marker="o", label="детерминированный")
    plt.plot(xs, probabilistic, marker="o", label="вероятностный")
    plt.plot(xs, quantum, marker="o", label="квантовый")
    plt.xlabel("n")
    plt.ylabel("запросы")
    plt.grid(True, alpha=0.3)
    plt.legend()
    plt.tight_layout()
    plt.savefig(OUT / "queries.png", dpi=120)
    plt.close()
    print("График queries.png сохранён.")


def order_of(a, n):
    value = 1
    for r in range(1, n + 1):
        value = value * a % n
        if value == 1:
            return r
    return None


def trial_factors(n):
    factors = []
    rest = n
    p = 2
    while p * p <= rest:
        while rest % p == 0:
            factors.append(p)
            rest //= p
        p += 1 if p == 2 else 2
    if rest > 1:
        factors.append(rest)
    return factors


def mod_mult_gate(b, n):
    bits = math.floor(math.log2(n - 1)) + 1
    size = 2**bits
    matrix = np.zeros((size, size))
    for x in range(n):
        matrix[(b * x) % n, x] = 1
    for x in range(n, size):
        matrix[x, x] = 1
    return UnitaryGate(matrix)


def assert_gate(b, n):
    bits = math.floor(math.log2(n - 1)) + 1
    gate = mod_mult_gate(b, n)
    for x in range(n):
        init = QuantumCircuit(bits)
        for i in range(bits):
            if (x >> i) & 1:
                init.x(i)
        init.append(gate, range(bits))
        probs = Statevector.from_instruction(init).probabilities_dict()
        key = max(probs, key=probs.get)
        assert int(key, 2) == (b * x) % n


def controlled_mod_mult(b, n):
    bits = math.floor(math.log2(n - 1)) + 1
    size = 1 << bits
    dim = size * 2
    matrix = np.zeros((dim, dim), dtype=complex)
    for x in range(size):
        matrix[x, x] = 1
    for x in range(n):
        matrix[((b * x) % n) + size, x + size] = 1
    for x in range(n, size):
        matrix[x + size, x + size] = 1
    return UnitaryGate(matrix)


def shor_circuit(a, n, m):
    bits = math.floor(math.log2(n - 1)) + 1
    qc = QuantumCircuit(m + bits, m)
    qc.x(m)
    qc.h(range(m))
    for k in range(m):
        b = pow(a, 2**k, n)
        if b == 1:
            continue
        qc.append(controlled_mod_mult(b, n), [*range(m, m + bits), k])
    qc.compose(QFT(m, inverse=True, do_swaps=True).decompose(), range(m), inplace=True)
    qc.measure(range(m), range(m))
    return qc


def counted_orders(counts, m, a, n):
    good = 0
    total = 0
    orders = {}
    for key, value in counts.items():
        bit = key.replace(" ", "")
        y = int(bit, 2)
        total += value
        r = Fraction(y, 2**m).limit_denominator(n).denominator
        if r > 1 and pow(a, r, n) == 1:
            good += value
            orders[r] = orders.get(r, 0) + value
    return good / total if total else 0, orders


def factor_from_order(a, n, r):
    if r % 2 == 1:
        return None
    x = pow(a, r // 2, n)
    if x == n - 1 or x == 1:
        return None
    left = math.gcd(x - 1, n)
    right = math.gcd(x + 1, n)
    if 1 < left < n:
        return left, n // left
    if 1 < right < n:
        return right, n // right
    return None


def measure_shor(a, n, m, shots, seed):
    qc = shor_circuit(a, n, m)
    sim = AerSimulator(method="statevector")
    return sim.run(qc, shots=shots, seed_simulator=seed).result().get_counts()


def shor_factor(n, bases):
    bits = math.floor(math.log2(n - 1)) + 1
    attempts = 0
    for a in bases:
        attempts += 1
        if math.gcd(a, n) != 1:
            factor = math.gcd(a, n)
            return factor, n // factor, a, attempts
        counts = measure_shor(a, n, 2 * bits, 2000, seed=a)
        _, orders = counted_orders(counts, 2 * bits, a, n)
        for r in orders:
            found = factor_from_order(a, n, r)
            if found:
                return found[0], found[1], a, attempts
    return None


def task_shor():
    print("\n== Задание 3. Шор, вариант 2: N=15, a=14 ==")
    n, a = N_VARIANT, A_VARIANT
    assert math.gcd(a, n) == 1
    factors = trial_factors(n)
    r = order_of(a, n)
    print(f"множители перебором {factors}, порядок r={r}")
    print("N должно быть составным: у простого нет нетривиального делителя.")
    bits = math.floor(math.log2(n - 1)) + 1
    for k in range(2 * bits):
        b = pow(a, 2**k, n)
        if b != 1:
            assert_gate(b, n)
    print("Все M_b проверены на x < N.")

    phi = sum(math.gcd(i, r) == 1 for i in range(r))
    expect = phi / r
    print(f"phi(r)/r = {expect:.4f}")
    print(f"a^(r/2) mod N = {pow(a, r // 2, n)} (для a=14 это N-1 → порядок не даёт множители)")
    for m in (bits + 1, 2 * bits - 1, 2 * bits):
        rate, orders = counted_orders(measure_shor(a, n, m, 2000, seed=m), m, a, n)
        print(f"m={m}: доля {rate:.4f}, отличие от phi(r)/r = {abs(rate - expect):.4f}")
        if orders:
            found = factor_from_order(a, n, max(orders, key=orders.get))
            print("частый порядок", max(orders, key=orders.get), "даёт множители", found)

    print("\n== Задание 4 ==")
    rates = []
    for seed in range(5):
        rate, _ = counted_orders(measure_shor(a, n, 2 * bits, 1024, seed=100 + seed), 2 * bits, a, n)
        rates.append(rate)
        print(f"запуск {seed}: {rate:.4f}")
    mean = float(np.mean(rates))
    std = float(np.std(rates, ddof=1))
    t = math.ceil(math.log(0.01) / math.log(1 - expect))
    print(f"среднее {mean:.4f}, стд {std:.4f}, phi(r)/r={expect:.4f}")
    print(f"повторов для вероятности успеха >= 0.99: T={t}")

    print("\n== Задание 6 ==")
    # a=14 даёт r=2 и a^(r/2)≡-1; множители ищем другими основаниями
    result = shor_factor(n, [a, 2, 4, 7, 8, 11, 13])
    assert result is not None
    p, q, base, attempts = result
    p, q = sorted((p, q))
    assert p * q == n and 1 < p < n and 1 < q < n
    assert sorted(trial_factors(n)) == [p, q]
    print(f"множители {p} * {q} = {n}, основание {base}, попыток {attempts}")
    print("a=14: чётный r=2, но a^(r/2)≡-1 mod N — классический провал, нужен другой a.")


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    print("ЛР6, вариант 2")
    task_deutsch()
    task_dj()
    task_shor()
    print("\nГотово. График:", OUT)


if __name__ == "__main__":
    main()
