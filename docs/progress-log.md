# Progress log

- 2026-12-21: repository made from the base, Katamari taken out; code generation completes; forge reader and shader
  scan (17,227 shaders).
- 2026-12-22: Renut moved to this game's Direct3D (docs/ac1-notes.md); first PC build started. Not run yet.
- 2026-12-22, evening: the shader step of the first PC build took 32 minutes for 17,227 shaders, no failure (124 MB of
  compressed DXIL and SPIR-V). 91 more shaders found in the executable, for the next build. ac1-nx-installer started: the
  .forge decoder (byte for byte the C reader's output on three archives, 17 runs), the shader records, the Bink movies.
