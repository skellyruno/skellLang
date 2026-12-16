"""Independent CPU NumPy transfer audit; not a SkellLang native benchmark.
Data: sklearn.datasets.load_iris and load_wine, bundled UCI measurements.
Three fixed stratified 70/30 splits; fit scaling on train only.
"""
import csv
import sys
import numpy as np
from sklearn.datasets import load_iris, load_wine
from sklearn.model_selection import train_test_split


def trial(x, y, seed, rate, champion):
    train, test = train_test_split(np.arange(len(y)), test_size=.3, random_state=seed, stratify=y)
    x = (x - x[train].mean(axis=0)) / np.maximum(x[train].std(axis=0), 1e-12)
    rng = np.random.default_rng(seed)
    dims = (x.shape[1], 24, 12, len(np.unique(y)))
    weights = []
    for a, b in zip(dims, dims[1:]):
        limit = np.sqrt(6. / (a + b))
        weights.extend([rng.uniform(-limit, limit, (a, b)), np.zeros(b)])
    first = [np.zeros_like(w) for w in weights]
    second = [np.zeros_like(w) for w in weights]
    p = q = 1.

    def forward(z):
        acts = [z]
        for layer in range(3):
            z = z @ weights[2*layer] + weights[2*layer+1]
            acts.append(np.tanh(z) if layer < 2 else z)
            z = acts[-1]
        return acts

    for step in range(600):
        idx = rng.choice(train, 32, replace=True)
        acts = forward(x[idx])
        logits = acts[-1] - acts[-1].max(axis=1, keepdims=True)
        delta = np.exp(logits)
        delta /= delta.sum(axis=1, keepdims=True)
        delta[np.arange(len(idx)), y[idx]] -= 1
        delta /= len(idx)
        grads = [None] * 6
        for layer in (2, 1, 0):
            grads[2*layer] = acts[layer].T @ delta
            grads[2*layer+1] = delta.sum(axis=0)
            if layer:
                delta = (delta @ weights[2*layer].T) * (1 - acts[layer]**2)
        if champion:
            t = step / (50. + step)
            signal = (t + .1)*.1 + 1e-8
            gate = signal / (1 + signal)
            a1, a2 = .05 + .2*gate, .001 + .019*gate
            b1, b2 = 1-a1, 1-a2
        else:
            b1, a1, b2, a2 = .9, .1, .999, .001
        p *= b1
        q *= b2
        for j, g in enumerate(grads):
            first[j] = b1*first[j] + a1*g
            second[j] = b2*second[j] + a2*g*g
            sigma = np.sqrt(second[j]/(1-q))
            denom = (sigma+.1)*.1+1e-8 if champion else sigma+1e-8
            weights[j] -= rate*(first[j]/(1-p))/denom
            if not np.isfinite(weights[j]).all():
                raise FloatingPointError('nonfinite optimizer update')
    logits = forward(x[test])[-1]
    stable = logits - logits.max(axis=1, keepdims=True)
    loss = np.mean(np.log(np.exp(stable).sum(axis=1)) - stable[np.arange(len(test)), y[test]])
    return int((logits.argmax(axis=1)==y[test]).sum()), len(test), float(loss)


def main(path):
    with open(path, 'x', newline='') as f:
        out = csv.writer(f)
        out.writerow(['dataset','seed','optimizer','rate','steps','correct','total','loss'])
        for name, load in [('iris', load_iris), ('wine', load_wine)]:
            x, y = load(return_X_y=True)
            for seed in (17,43,97):
                for kind, rate in [('adam',.003),('adam',.006),('adam',.012),('champion',.006)]:
                    score = trial(x, y, seed, rate, kind=='champion')
                    out.writerow([name,seed,kind,rate,600,*score])


if __name__ == '__main__':
    main(sys.argv[1])
