## Blueprint layout (required)

Applies to every Blueprint function, macro or graph section that is added or modified, anywhere in the project.

- No overlapping nodes, and no wires that cross each other or run behind nodes.
- Main execution runs left to right in one line; each step has its input nodes below and to the left of it.
- In functions, store values used in several places in clearly named local variables instead of running long wires. In event graphs, repeat the getter node next to where it is used.
- Leave room for real node sizes: nodes with typed-in vector values, traces and struct breaks are wider or taller than normal.
- When modifying an existing graph, tidy the part being changed. Leave unrelated nodes and the user's own arrangement alone.
- Tidying must not change behavior: compile, read the links back, and re-test if nodes were rebuilt.
- Before finishing, look at the graph in the editor at 1:1 zoom and fix any overlap. Node positions alone do not show node sizes.

## Working conventions

- Preserve unrelated assets, settings, and user work.
- Before modifying assets, state which assets will be changed.
- Prefer read-only inspection first; verify results in the live editor where possible.
- For any game-development task, load the `router` skill first and follow the skill it points to.
