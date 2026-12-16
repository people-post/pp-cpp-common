# Coded failures: how a layer's errors escalate

How `CodedFailure<Err>` and `CodedRoe<T, Err>` ([`common/CodedFailure.h`](../include/common/CodedFailure.h)) are used:
a layer's failures carry its own stable codes, and each layer reports its child's failure in its own codes. This is
about errors inside a process; a wire format or an HTTP surface has its own codes and versions.

## Two kinds of error

| Kind | When |
|------|------|
| `CodedFailure<Module::Err>` | Control flow inside a layer that callers branch on: retry or not, dial again, give up. The codes are the module's own, stable `int32_t` values. |
| `Error` / `Roe<T>` (`common/Error.h`) | A failure no caller tells apart: codecs, one-off parsers, a path that treats every failure the same. |

A user-facing error catalog (the words a person sees) is a third thing and lives above this repository. Codes drive
logic; the catalog drives copy. Neither replaces the other.

## A layer's shape

```cpp
class Dialer {
public:
  enum class Err : int32_t { Unreachable = 1, Refused = 2, Generic = 3 };
  using Failure = CodedFailure<Err>;

  CodedRoe<Channel, Err> Open(const Address& to);

private:
  /** The immediate child's failure, in this layer's codes. */
  static Failure WrapLinkFailure(const Link::Failure& child) {
    Err err = Err::Generic;
    switch (child.GetCode()) {
      case Link::Err::Timeout: err = Err::Unreachable; break;
      case Link::Err::Refused: err = Err::Refused; break;
      default: break;
    }
    return Failure::Of(err, detail::AppendFrom("dialer: open failed", "link", child.message));
  }
};
```

- `Failure::Of(err, detail)` makes one. `GetCode()` gives the code back as the enum.
- Codes are the module's and never change meaning once released. A `CodedRoe` that holds a value is the success: an
  enum may name `Ok = 0` for a layer that also reports outcomes in it, but a failure never carries it.
  [`ExtArea::Err`](../include/common/ExtArea.h) is a layer in this repository coded this way (its codes start at 1).
- `CodedRoe<T, Err>` is a `ResultOrError` whose error is that failure: `CodedRoe<void, Err>` for an operation with no
  value.

## Each parent owns its codes

Errors follow the same tree as ownership: the object that owns a child chooses what its callers see.

1. **The parent chooses the code it returns.** A caller never receives a child's enum through a parent.
2. **A parent reads only its immediate child's code** (`switch (child.GetCode())`), never a grandchild's enum. What
   happened further down is in the message.
3. **Callers branch on `GetCode()` of the layer they call.** Retries, backoff and "dial a fresh link next time" are
   decided by codes, never by message text.
4. **`message` is for people reading logs and support.** It is not a wire field or a UI key, and nothing parses it.

## The message chain

Each layer adds one `[label: …]` segment for itself when it wraps its child. `detail::AppendFrom(detail, label,
child_message)` returns `detail [label: child_message]`, or `detail` alone when the child's message is empty:

```text
dialer: open failed [link: link: transport failed [connection: reset by peer]]
```

- Pass the child's `message` as it is: the grandchildren's context is already in it.
- Do not read a grandchild's code to rebuild that context.

## Adapter or owner

| Boundary | Wrap |
|----------|------|
| **An adapter:** the same operation behind another type (a port over a manager, a feature-isolation boundary) | Identity: the same code values and the same `message`, no extra segment. Its codes must equal the wrapped ones, value for value, and a test says so. |
| **An owner:** a new layer that owns the operation | Map the child's code to the layer's own `Err` and add one `AppendFrom` segment. |

## Coding a layer

1. Add `enum class Err : int32_t` and `using Failure = CodedFailure<Err>`, in the layer's header or a `*Errors.h`
   beside it.
2. Write its wrap (`WrapLinkFailure`, or whatever names the child) with a `switch` on the immediate child's `Err`.
3. Wrap at every exit where a child's failure leaves the layer. Never `Error(child.message)`: the code is lost.
4. Add `Is…` helpers only where several callers branch the same way.
5. Test `GetCode()` at the boundary (or what it became above). A message assert is optional, useful for the chain.
6. A failure a person sees maps to the user-facing catalog at the top: the code chooses the words.

Leave a layer uncoded until a caller or the UI needs to tell its failures apart.

## Not this

- Returning a child's `CodedRoe` from a parent of another `Err` without a wrap: the child's codes leak upward.
- `Error(result.error().message)` where the caller could branch on `GetCode()`.
- Two tables of the same codes kept by hand with values that drift (an adapter's codes equal its child's).
- Coding user-facing strings (a PIN, sign-in, network messages) as a layer's `Err`: those are the catalog's.

## Tests

- `EXPECT_EQ(failure.GetCode(), Module::Err::…)` before message asserts.
- Message asserts for `AppendFrom` chains, where the chain is what regressed.
- An adapter's test: the adapter's code equals the wrapped operation's for the same failure.
