# Spec Delta

## ADDED Requirements

### Requirement: Model tensor shape validation

The gpt-demo SHALL validate every tensor it consumes against the fixed GPT-OSS-20B shape before allocating a destination buffer, taking a raw pointer, or dequantizing. Validation SHALL check that the tensor name resolves and that its GGUF type, declared element count and the byte size implied by them match the fixed shape. A model that fails validation SHALL be rejected with an error message and a non-zero exit, and the demo SHALL NOT write any weight or activation buffer from it.

#### Scenario: Mis-shaped norm tensor is rejected

- **WHEN** `output_norm.weight` is declared as F32 with a dimension that implies more elements than the fixed hidden size
- **THEN** the demo reports the invalid model and exits non-zero
- **AND** no write occurs into the fixed-size norm buffer

#### Scenario: Raw-pointer tensors are validated

- **WHEN** a Q8_0 or MXFP4 weight tensor that the forward pass reads through a raw pointer has a type or element count that differs from the fixed shape
- **THEN** the demo rejects the model before the forward pass can read that tensor

#### Scenario: Valid fixture loads unchanged

- **WHEN** the GPT-OSS-20B fixture that matches the fixed shape is loaded
- **THEN** validation passes and the demo produces the same greedy tokens as before this change