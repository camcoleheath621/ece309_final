# Final Project Design Log
**Author:** Camden Heath · **P2 code used:** P3 repository carry-over (verification recorded in SETUP.md) · **P3 code used:** P3 repository carry-over (verification recorded in SETUP.md)
**Tools used:** Codex: explained the project, copied the eight P2/P3 carry-over files, configured VS Code and Git, and checked the starter build/tests. Codex was also used for debugging code I wrote, explanations, and for concept questions. Development also used VS Code, Git, CMake, and Ubuntu WSL2


## 1. LRU cache: why get and put are O(1)
The cache combines an unordered map with a manually implemented doubly linked list. The map finds nodes by key, while the list tracks usage order from most recent at the head to least recent at the tail.

For a `get()` hit on a middle node, `unlink()` connects the previous node’s `next` to the following node and the following node’s `prev` to the previous node. It clears the detached node’s links. `push_front()` sets its `prev` to null and `next` to the old head, updates the old head’s `prev`, and assigns `head_` to the node.

For eviction, I save the tail. Unlinking sets its previous node’s `next` to null, or clears `head_` if it was the only entry. It updates `tail_` and clears the victim’s links. I erase the map entry before deleting the node. Insertion sets the new node’s `prev` to null and `next` to the old head, updates the old head’s `prev` or assigns `tail_` if empty, then updates `head_`.

These fixed pointer changes and expected O(1) hash lookup give expected O(1) `get()` and `put()`. Searching the list would take O(n).

## 2. Heap and top_k
`top_k()` retains at most k candidates in a min-heap. Its root is the smallest retained candidate, which is replaced when a larger item arrives. Heap updates cost O(log k), giving O(n log k) processing rather than O(n log n) full sorting.

Popping produces ascending order, which I reverse for largest-first results. Reversing the heap’s storage directly would fail because heap order is not fully sorted.

For 100,000 random integers and k = 10, `top_k()` took **17.4005 ms**, compared with **145.327 ms** for a full descending sort. Both used identical input and produced matching selected values.

## 3. BST height
Increasing memory IDs make a plain BST grow into a rightward chain. Its height becomes n, and finding a deep record can take O(n). To solve this, I implemented AVL balancing by storing subtree heights and using rotations after insertion and removal.

| Records | Insertion order | Plain BST height | AVL height |
|---|---|---:|---:|
| 1,000 | Sequential | 1,000 | 10 |
| 1,000 | Shuffled | 25 | 12 |
| 10,000 | Sequential | 10,000 | 14 |
| 10,000 | Shuffled | 36 | 16 |

For 10,000 sequential records, the baseline took **8061.04 ms** to insert, compared with **84.7452 ms** for AVL. For shuffled records, the plain baseline took **54.0148 ms**, while AVL took **97.277 ms**. Balancing greatly improved the ordered case, however, it introduced overhead when the unbalanced tree already had a reasonable shape.

After 5,000 random removals, AVL heights were **14** and **15** for the sequentially and randomly built trees. Removal times were **16.184 ms** and **13.2955 ms**. The benchmark also checked that removed records were absent and surviving records retained their text. The plain baseline stores nodes in a vector, while my AVL allocates separate nodes. These measurements compare complete implementations, including allocation and bookkeeping, rather than isolating rotation costs.

## 4. Three colors in DFS
DFS uses white for unvisited skills, gray for skills on the active path, and black for completed skills. An edge to gray indicates a cycle. An edge to black means the requirement was already processed and should be skipped.

Consider `a → b`, `a → c`, `b → d`, and `c → d`. Reaching `d` again through `c` is not a cycle. A check that treats every visited node as a cycle would incorrectly reject this diamond.

The helper appends each skill after visiting its requirement which produces dependency-first order. Its active-path vector also ensures cycle messages exclude branches that have already finished.

## 5. Inverted index vs. linear scan
The inverted index maps words to document IDs. Search follows posting lists for distinct query words, accumulates document scores, and selects results using `top_k()`. Repeated words only count once, and smaller document IDs win when scores are tied.

| Documents | Index ms/query | Linear ms/query |
|---|---:|---:|
| 100 | 0.216387 | 2.93538 |
| 1,000 | 1.51016 | 25.7243 |
| 5,000 | 6.94454 | 137.26 |

Each average used ten repetitions of three queries ( 30 queries). Results matched the provided linear baseline. Both times increased because common words matched many documents, but indexing avoided repeatedly tokenizing the entire collection.

Measurements used the Ubuntu development build with sanitizers enabled. They describe this workload and environment, not guaranteed performance on every input.

## 6. Threat model
The default chain rejects unlisted programs and command lines containing forbidden patterns. Confirmation adds user review, while rate limiting restricts how many requests that policy allows within its window. However, these checks are not a complete sandbox. For example, an allowed interpreter such as `python3` can express behavior that substring filtering does not understand. Commands stay simulated in this project, so permission decisions never cause actual shell execution.

## 7. What I would design differently
I would write more focused tests while implementing each operation instead of waiting until later. This would help catch errors earlier and make debugging easier. I would also investigate ways to reduce repeated work in the AVL implementation, such as avoiding unnecessary height updates when an insertion is rejected as a duplicate. I would measure any changes before deciding whether they actually improve performance.