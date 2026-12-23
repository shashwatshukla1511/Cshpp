#!/usr/bin/env python3
"""End-to-end edge-case test suite for csh++."""

import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

DEFAULT_BINARY = Path(__file__).resolve().parent.parent / "build" / "csh++"
BINARY = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else DEFAULT_BINARY
PROMPT = "$ "


def strip_prompts(raw: str) -> str:
    if raw.endswith(PROMPT):
        raw = raw[: -len(PROMPT)]
    return re.sub(r"(?m)^(?:\$ )+", "", raw)


def make_exec(path: Path, body: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("#!/bin/sh\n" + body, encoding="utf-8")
    path.chmod(0o755)


def run_shell(
    script: str,
    cwd: Path,
    env: dict[str, str] | None = None,
    timeout: float = 5.0,
) -> tuple[int, str, str, float]:
    start = time.monotonic()
    res = subprocess.run(
        [str(BINARY)],
        input=script,
        text=True,
        capture_output=True,
        cwd=str(cwd),
        env=env,
        timeout=timeout,
    )
    elapsed = time.monotonic() - start
    return res.returncode, strip_prompts(res.stdout), res.stderr, elapsed


def main() -> int:
    if not BINARY.is_file():
        print(f"ERROR: binary not found at {BINARY}")
        return 1

    passed = 0
    failed = 0

    def check(name: str, fn) -> None:
        nonlocal passed, failed
        try:
            fn()
            print(f"PASS  {name}")
            passed += 1
        except Exception as exc:
            print(f"FAIL  {name}: {exc}")
            failed += 1

    with tempfile.TemporaryDirectory(prefix="cshpp_tests_") as tmp_str:
        tmp = Path(tmp_str)
        start_dir = tmp / "start"
        other_dir = tmp / "other"
        fake_home = tmp / "home"
        bin_first = tmp / "bin_first"
        bin_second = tmp / "bin_second"
        spaced_dir = tmp / "dir with spaces"
        start_dir.mkdir()
        other_dir.mkdir()
        (fake_home / "sub").mkdir(parents=True)
        (bin_first / "dup_cmd").mkdir(parents=True)  # directory with +x bit

        make_exec(bin_second / "dup_cmd", "echo real_exec\n")
        spaced_exe = spaced_dir / "my tool"
        make_exec(spaced_exe, 'printf "ok:%s\\n" "$1"\n')

        real_start = os.path.realpath(start_dir)
        real_other = os.path.realpath(other_dir)
        real_home = os.path.realpath(fake_home)
        real_sub = os.path.realpath(fake_home / "sub")

        def base_env(**overrides: str | None) -> dict[str, str]:
            env = dict(os.environ)
            for k, v in overrides.items():
                if v is None:
                    env.pop(k, None)
                else:
                    env[k] = v
            return env

        # --- echo & parsing ---
        def test_echo_basic():
            rc, out, err, _ = run_shell("echo hello   world\n", start_dir)
            assert (rc, out, err) == (0, "hello world\n", ""), (rc, out, err)

        def test_echo_no_trailing_space():
            rc, out, err, _ = run_shell("echo hi | wc -c\n", start_dir)
            assert rc == 0 and out.strip() == "3" and err == "", (rc, out, err)

        def test_echo_empty():
            rc, out, err, _ = run_shell("echo\n", start_dir)
            assert (rc, out, err) == (0, "\n", ""), (rc, out, err)

        def test_empty_and_whitespace_lines():
            rc, out, err, _ = run_shell("\n   \n\t\n", start_dir)
            assert (rc, out, err) == (0, "", ""), (rc, out, err)

        def test_quotes_and_escapes():
            rc, out, err, _ = run_shell(
                'echo "hello world" \'a   b\' c\\ d "Hello""World"\n', start_dir
            )
            assert (rc, out, err) == (0, "hello world a   b c d HelloWorld\n", ""), (rc, out, err)

        def test_quoted_executable():
            rc, out, err, _ = run_shell(f'"{spaced_exe}" arg1\n', start_dir)
            assert (rc, out, err) == (0, "ok:arg1\n", ""), (rc, out, err)

        # --- type & resolvePath (S_ISREG) ---
        def test_type_builtins():
            rc, out, err, _ = run_shell("type echo type pwd cd exit\n", start_dir)
            expected = "".join(f"{c} is a shell builtin\n" for c in ("echo", "type", "pwd", "cd", "exit"))
            assert (rc, out, err) == (0, expected, ""), (rc, out, err)

        def test_type_continues_after_missing():
            rc, out, err, _ = run_shell("type nope echo\n", start_dir)
            assert (rc, out, err) == (1, "nope: not found\necho is a shell builtin\n", ""), (rc, out, err)

        def test_resolve_skips_dir_on_path():
            env = base_env(PATH=f"{bin_first}:{bin_second}:{os.environ.get('PATH', '')}")
            rc, out, err, _ = run_shell("type dup_cmd\n", start_dir, env=env)
            assert (rc, out, err) == (0, f"dup_cmd is {bin_second / 'dup_cmd'}\n", ""), (rc, out, err)

        # --- pwd & cd ---
        def test_cd_and_pwd():
            rc, out, err, _ = run_shell(f'cd "{other_dir}"\npwd\n', start_dir)
            assert (rc, out, err) == (0, f"{real_other}\n", ""), (rc, out, err)

        def test_cd_home_and_tilde():
            env = base_env(HOME=str(fake_home))
            rc1, out1, err1, _ = run_shell("cd\npwd\n", start_dir, env=env)
            rc2, out2, err2, _ = run_shell("cd ~\npwd\n", start_dir, env=env)
            rc3, out3, err3, _ = run_shell("cd ~/sub\npwd\n", start_dir, env=env)
            assert (rc1, out1, err1) == (0, f"{real_home}\n", ""), (rc1, out1, err1)
            assert (rc2, out2, err2) == (0, f"{real_home}\n", ""), (rc2, out2, err2)
            assert (rc3, out3, err3) == (0, f"{real_sub}\n", ""), (rc3, out3, err3)

        def test_cd_missing_dir():
            missing = tmp / "no_such_dir"
            rc, _, err, _ = run_shell(f'cd "{missing}"\n', start_dir)
            assert rc == 1 and str(missing) in err, (rc, err)

        def test_cd_unset_home():
            rc, _, err, _ = run_shell("cd\n", start_dir, env=base_env(HOME=None))
            assert rc == 1 and "HOME not set" in err, (rc, err)

        def test_cd_in_pipeline_isolated():
            rc, out, err, _ = run_shell(f'cd "{other_dir}" | cat\npwd\n', start_dir)
            assert (rc, out, err) == (0, f"{real_start}\n", ""), (rc, out, err)

        # --- exit & last_status_ ---
        def test_exit_code_and_wrap():
            rc1, out1, _, _ = run_shell("echo bye\nexit 42\n", start_dir)
            rc2, _, _, _ = run_shell("exit 258\n", start_dir)
            assert (rc1, out1) == (42, "bye\n"), (rc1, out1)
            assert rc2 == 2, rc2

        def test_exit_bad_args():
            rc1, _, err1, _ = run_shell("exit abc\n", start_dir)
            rc2, out2, err2, _ = run_shell("exit 1 2\necho still_here\n", start_dir)
            assert rc1 == 2 and "numeric argument required" in err1, (rc1, err1)
            assert rc2 == 0 and out2 == "still_here\n" and "too many arguments" in err2, (rc2, out2, err2)

        def test_exit_in_pipeline_isolated():
            rc, out, err, _ = run_shell("exit 9 | cat\necho alive\n", start_dir)
            assert (rc, out, err) == (0, "alive\n", ""), (rc, out, err)

        def test_missing_cmd_127_and_exit_inherits():
            rc, _, err, _ = run_shell("definitely_missing_cmd_xyz\nexit\n", start_dir)
            assert rc == 127 and "command not found" in err, (rc, err)

        # --- redirections & FD restore ---
        def test_stdout_write_and_append():
            out_file = tmp / "stdout.txt"
            script = f'echo first 1> "{out_file}"\necho second 1>> "{out_file}"\n'
            rc, out, err, _ = run_shell(script, start_dir)
            assert (rc, out, err) == (0, "", ""), (rc, out, err)
            assert out_file.read_text() == "first\nsecond\n", out_file.read_text()

        def test_multiple_redirection_override():
            f1, f2 = tmp / "ov1.txt", tmp / "ov2.txt"
            rc, out, err, _ = run_shell(f'echo a 1> "{f1}" 1> "{f2}"\n', start_dir)
            assert (rc, out, err) == (0, "", ""), (rc, out, err)
            assert f1.read_text() == "" and f2.read_text() == "a\n"

        def test_stderr_write_and_append():
            err_file = tmp / "stderr.txt"
            script = (
                f'sh -c \'echo err1 >&2\' 2> "{err_file}"\n'
                f'sh -c \'echo err2 >&2\' 2>> "{err_file}"\n'
            )
            rc, out, err, _ = run_shell(script, start_dir)
            assert (rc, out, err) == (0, "", ""), (rc, out, err)
            assert err_file.read_text() == "err1\nerr2\n", err_file.read_text()

        def test_stdin_redirect_and_missing():
            in_file = tmp / "in.txt"
            in_file.write_text("from_file\n", encoding="utf-8")
            missing = tmp / "missing_in.txt"
            rc1, out1, err1, _ = run_shell(f'cat < "{in_file}"\n', start_dir)
            rc2, _, err2, _ = run_shell(f'cat < "{missing}"\n', start_dir)
            assert (rc1, out1, err1) == (0, "from_file\n", ""), (rc1, out1, err1)
            assert rc2 == 1 and err2 != "", (rc2, err2)

        def test_builtin_fd_restore_success_and_failure():
            out_file = tmp / "builtin.txt"
            missing = tmp / "no_such_in.txt"
            rc1, out1, err1, _ = run_shell(
                f'echo redirected > "{out_file}"\necho back\n', start_dir
            )
            rc2, _, err2, _ = run_shell(f'echo fail < "{missing}"\n', start_dir)
            rc3, out3, err3, _ = run_shell(
                f'echo fail < "{missing}"\necho recovered\n', start_dir
            )
            assert (rc1, out1, err1) == (0, "back\n", "") and out_file.read_text() == "redirected\n"
            assert rc2 == 1 and err2 != "", (rc2, err2)
            assert rc3 == 0 and out3 == "recovered\n" and err3 != "", (rc3, out3, err3)

        # --- pipelines ---
        def test_three_stage_pipeline():
            rc, out, err, _ = run_shell("printf 'b\\na\\nc\\n' | sort | head -n 1\n", start_dir)
            assert (rc, out, err) == (0, "a\n", ""), (rc, out, err)

        def test_pipeline_last_status():
            rc1, _, _, _ = run_shell("false | true\n", start_dir)
            rc2, _, _, _ = run_shell("true | false\n", start_dir)
            assert (rc1, rc2) == (0, 1), (rc1, rc2)

        # --- background & WNOHANG reaping ---
        def test_bg_non_blocking():
            rc, out, err, elapsed = run_shell(
                "sleep 0.8 > /dev/null 2> /dev/null &\necho immediate\n",
                start_dir,
            )
            lines = out.splitlines()
            assert rc == 0 and err == "", (rc, err)
            assert len(lines) == 2 and re.fullmatch(r"\[bg\] \d+", lines[0]) and lines[1] == "immediate", lines
            assert elapsed < 0.5, f"Shell blocked for {elapsed:.2f}s on background sleep"

        def test_bg_cat_gets_dev_null():
            rc, out, err, _ = run_shell("cat &\necho still_alive\n", start_dir)
            lines = out.splitlines()
            assert rc == 0 and err == "", (rc, err)
            assert len(lines) == 2 and re.fullmatch(r"\[bg\] \d+", lines[0]) and lines[1] == "still_alive", lines

        def test_bg_cd_and_pipeline():
            pipe_out = tmp / "bg_pipe.txt"
            rc1, out1, err1, _ = run_shell(f'cd "{other_dir}" &\npwd\n', start_dir)
            lines = out1.splitlines()
            assert rc1 == 0 and err1 == "" and lines[-1] == real_start, (rc1, out1, err1)
            rc2, _, err2, _ = run_shell(
                f'echo piped_bg | cat > "{pipe_out}" &\nsleep 0.2\n', start_dir
            )
            assert rc2 == 0 and err2 == "" and pipe_out.read_text() == "piped_bg\n"

        def test_bg_zombie_reaped():
            proc = subprocess.Popen(
                [str(BINARY)],
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                cwd=str(start_dir),
            )
            try:
                assert proc.stdin is not None and proc.stdout is not None
                proc.stdin.write("sleep 0.15 > /dev/null 2> /dev/null &\n")
                proc.stdin.flush()
                line = proc.stdout.readline()
                match = re.search(r"\[bg\] (\d+)", line)
                assert match, f"Expected '[bg] <pid>', got {line!r}"
                bg_pid = match.group(1)

                time.sleep(0.35)
                proc.stdin.write("\n")
                proc.stdin.flush()
                time.sleep(0.1)

                ps = subprocess.run(
                    ["ps", "-o", "state=", "-p", bg_pid],
                    text=True,
                    capture_output=True,
                )
                state = ps.stdout.strip()
                assert not state.startswith("Z"), f"PID {bg_pid} remained zombie (state={state!r})"
            finally:
                if proc.stdin and not proc.stdin.closed:
                    proc.stdin.close()
                proc.wait(timeout=5)

        tests = [
            ("echo basic", test_echo_basic),
            ("echo no trailing space", test_echo_no_trailing_space),
            ("echo no args", test_echo_empty),
            ("empty and whitespace lines", test_empty_and_whitespace_lines),
            ("quotes and escapes", test_quotes_and_escapes),
            ("quoted executable", test_quoted_executable),
            ("type builtins", test_type_builtins),
            ("type continues after missing", test_type_continues_after_missing),
            ("resolvePath skips dir on PATH (S_ISREG)", test_resolve_skips_dir_on_path),
            ("cd and pwd", test_cd_and_pwd),
            ("cd HOME, ~, ~/", test_cd_home_and_tilde),
            ("cd missing dir", test_cd_missing_dir),
            ("cd unset HOME", test_cd_unset_home),
            ("cd in pipeline isolated", test_cd_in_pipeline_isolated),
            ("exit code and unsigned char wrap", test_exit_code_and_wrap),
            ("exit invalid / too many args", test_exit_bad_args),
            ("exit in pipeline isolated", test_exit_in_pipeline_isolated),
            ("missing command 127 & bare exit inherits", test_missing_cmd_127_and_exit_inherits),
            ("stdout redirect 1> and 1>>", test_stdout_write_and_append),
            ("multiple redirection override", test_multiple_redirection_override),
            ("stderr redirect 2> and 2>>", test_stderr_write_and_append),
            ("stdin redirect < and missing file", test_stdin_redirect_and_missing),
            ("builtin FD restore on success/failure", test_builtin_fd_restore_success_and_failure),
            ("three-stage pipeline", test_three_stage_pipeline),
            ("pipeline last-stage exit status", test_pipeline_last_status),
            ("background non-blocking return", test_bg_non_blocking),
            ("background cat gets /dev/null stdin", test_bg_cat_gets_dev_null),
            ("background cd isolated & pipeline works", test_bg_cd_and_pipeline),
            ("background zombie reaped via WNOHANG", test_bg_zombie_reaped),
        ]

        for name, fn in tests:
            check(name, fn)

    print(f"\n{passed}/{passed + failed} passed")
    return 0 if failed == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
