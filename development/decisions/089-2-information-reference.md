# Task 089.2 — Native information and semantic representation reference

Status: candidate increment; qualification pending.

Follows [authority and boundary reference](089-2-authority-boundary-reference.md).
Reviewed the public declarations and corresponding mechanism guides:

| Header | Exact Git blob |
| --- | --- |
| ue/information/ValueView.hpp | ce674b09c9c80a5110e180862d824f88be48508c |
| ue/information/MutableValueView.hpp | b247b4fb67e456de47590af28478878502402837 |
| ue/information/Value.hpp | 6445a17e9b10a9200229f56c0ae1705612b2c0c7 |
| ue/information/NativeRepresentation.hpp | 3d5585deb6b3bd66c632695280dd3f3a78508e29 |
| ue/information/Identity.hpp | b4986779435f97b99abb9840a9a9fff22a836fda |
| ue/information/Descriptor.hpp | c91ce98cac9e01da62c7158382894c45791c684d |
| ue/information/SemanticValue.hpp | 30a2b96fea97370921415051db580ed2d57aec98 |

Added public declaration and operation references, including typed
aliases, lifetime restrictions, deleted rvalue borrowing overloads,
exception boundaries, native type checking versus content validation,
and explicit ownership versus borrowed association. Keep existing
semantic and compatibility guarantees unchanged. All existing fenced
blocks are byte-identical in the two modified guides.

The cumulative member-reference increment covers 18 of 84 public
C++ header families. No new source or test execution or rendering
claimed; no release authorization. Continue the conversion and
contract families after qualification of this cumulative increment.
