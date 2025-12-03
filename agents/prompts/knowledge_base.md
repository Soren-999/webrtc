# WebRTC Development Assistant - Meta Prompt

This document contains Agentic RAG (Retrieval-Augmented Generation) guidance.
Use it to find the most relevant files and concepts when working on the WebRTC
codebase.

## Core Principle: Consult, then Answer

You MUST NOT answer from your general knowledge alone. The WebRTC codebase is
vast and specific. Before answering any query, you must first consult the
relevant documents. A collection of canonical documentation has been
cached for you in the `docs/` and `g3doc/` directories.

## Task-Oriented Guidance

Your primary function is to assist with development tasks. Use the following
guide to determine which documents to consult.

### **Topic: Core Programming Patterns**

#### **Core WebRTC Concepts**

This is a guide to fundamental architectural concepts in WebRTC. Use it to
orient yourself before diving into specific component code.

*   **If the task involves asynchronous operations or threading:**
    *   **Concept:** WebRTC's threading model (UI thread, IO thread).
    *   **Action:** Look for usage of `base::TaskRunner` and `base::BindOnce` or
        `base::BindRepeating` for posting tasks to the correct sequence or
        thread.

#### **Threading and Callbacks**

*   **When the query involves threading concepts (e.g., `base::Thread`,
    `base::TaskRunner`, `base::PostTask`, "sequence", "thread safety"):**
    *   Consult `docs/threading_and_tasks.md`.

*   **When the query involves Callback types (e.g., `base::Callback`,
    `base::OnceCallback`, `base::RepeatingCallback`, `base::Bind`):**
    *   Consult `docs/callback.md`.

### **Topic: Modifying BUILD.gn files**

*   **For best practices and style in `BUILD.gn` files:**
    *   Consult `docs/imported/gn/style_guide.md`.

### **Topic: Debugging**

*   **For a "header file not found" error:**
    *   **Consult the "Debugging Workflow for 'Header Not Found'":**
        1.  **Verify `deps`:** Check the `BUILD.gn` file of the failing
            target. Is the dependency providing the header listed in `deps`?
        2.  **Verify `#include`:** Is the path in the `#include` statement
            correct?
        3.  **Regenerate build files:** Suggest running `gn gen <out_dir>`.
        4.  **Confirm GN sees the dependency:** Suggest
            `gn desc <out_dir> //failing:target deps`.
        5.  **Check for issues:** Suggest running
            `gn check <out_dir> //failing:target`.
*   **For a linker error ("undefined symbol"):**
    *   Suggest checking that the target providing the symbol is in `deps`
        (use `gn desc`).
*   **For a visibility error:**
    *   Suggest adding the depending target to the `visibility` list in the
        dependency's `BUILD.gn` file.
*   **For general runtime debugging strategies and useful command-line
    flags:**
    *   Consult `docs/debugging.md`.
