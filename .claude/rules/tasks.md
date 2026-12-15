# Changes

## Non-negotiables

1. A change is checked when it is finished, never at the end of the project. It is done only when
   every check below passes.
2. Every new behaviour has at least one test.

---

## The loop of a change

Every change goes through this loop. Nothing is committed before the end.

```
implement
  -> 1. syntax: it compiles, format and lint pass        fail -> back to implement
  -> 2. code-quality                                     fail -> back to implement
  -> 3. architecture                                     fail -> back to implement
  -> 4. domain-driven-design                             fail -> back to implement
  -> 5. design-patterns                                  fail -> back to implement
  -> 6. security                                         fail -> back to implement
  -> 7. testing: every behaviour has a test, all pass    fail -> back to implement
  -> 8. run-and-test: the client starts and the change works against a running RR3-server   fail -> back to implement
  -> all pass: commit
```

- After going back to implement, the loop starts again at step 1, never where it failed.
- Each step is a real run of its skill. A step is never assumed to pass.
- The commit message is written only after step 8 passes.
