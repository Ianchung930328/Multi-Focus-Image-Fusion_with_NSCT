# Source references

Fixed release lineage: UVW_r2_20261208_193939, C_G_W111, UVW_source_r2_endpoint_exact.
The inference wrapper is new packaging code; core reused headers and OMP source hashes are recorded in source_reuse_hashes.csv.

OMP port: Ron Rubinstein, OMPBox v10 private/ompcore.c numerical algorithm; C ABI replaces MATLAB memory APIs. No MATLAB execution or MEX runtime. See licenses/OMPBox_README.txt and author toolbox notices.
NSCT: author toolbox filters / direction schedule source-based independent port, not author-output parity. See licenses/NSCT_README.txt.
MST-SR toolbox: Yu Liu et al., Information Fusion 24 (2015) 147-164. https://github.com/yuliu316316/MST-SR-Fusion-Toolbox

C_G_W111 adds deterministic constructed DCT256, fixed F03 image-space low update modulation and constant 0.25 L4 / 0.75 L2 output blend. It is a specific exploratory C++ research version, not the toolbox's original author method.

No original learned dictionary is included or loaded. DCT generation formula and payload hash are in README_繁體中文.md.
