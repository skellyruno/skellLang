# R9 — Independent DSP discovery and Skelly Skeleton contract

R7 parent 07b81306623f40d1ddcffdcc54eca1cb7541fbb1; CI 49781071814 succeeded.
R9 adds an optional NumPy research module for bounded FIR, first/second-order
IIR and memoryless cubic identification. The candidate search chooses the
smallest accepted structure among predeclared families, rejects rank-deficient
and ill-conditioned fits, and applies a conservative feedback contraction bound.
It does not discover arbitrary algorithms. Least-squares fits are approximate.
57 local regression tests passed, including 11 new. NumPy 2.3.5, SciPy 1.17.0.
Fresh evaluator-only 96-case run: 24/24 FIR, 24/24 IIR, 24/24 cubic passed;
12 tanh and 12 long FIR cases abstained; zero wrong accepted candidates.
Median solver CPU 3.349367 ms; batch wall 1.620980342 s; maximum held-out
absolute error 2.456368441983159e-15. Independent SciPy lfilter oracle.
One thread per BLAS/OMP; separate user/network namespace but filesystem
not confined. Not a security sandbox or a cross-engine speed competition.
Evaluator case data, random seed and answer archive stay out of Git.

## Skelly Skeleton — proposed architecture
Bones are separately versioned engines with their own objectives, checkpoints,
datasets, experimental results and independent release gates. Joints carry
versioned data contracts and evidence references, not raw private weights
or hidden test answers. SkellCore is the proposed owner of shared contracts
after review; SkellLang hosts the first prototype. SkellVision owns visual
observations, SkellForge discovery/creation, SkellMind reasoning and
orchestration, SkellNative execution, SkellLang typed semantics/compiler.
Each engine must continue functioning when a peer is absent. No engine
may promote its own proposal to independently verified status. Transfer
only reviewed artifacts with matching provenance and independent validation;
untrusted bytes are not authenticated merely by a digest. No automatic
training, deployment, model promotion, or access to other engines' private
data. Separate independent and cooperative benchmark tracks.
Joint reference v1 is a strict six-field metadata envelope with content,
input and producer SHA-256 identities. It is not authentication, transport,
permission enforcement, or a shared model runtime. Cross-repo integration
is outstanding; do not duplicate this contract in other repos until reviewed.
No binary-lifting, cryptographic bypass or external challenge recovery claim.
