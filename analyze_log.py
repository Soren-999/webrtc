import argparse


def analyze_log(log_content):
    """
    Analyzes the log content to count captures within flights and blocks.
    """
    lines = log_content.strip().split('\n')

    blocks = []
    current_block_lines = []
    compute_done_count = 0
    for line in lines:
        current_block_lines.append(line)
        if "COMPUTE DONE" in line:
            compute_done_count += 1
            if compute_done_count % 2 == 0:
                blocks.append(current_block_lines)
                current_block_lines = []
    if current_block_lines:
        blocks.append(current_block_lines)

    for i, block in enumerate(blocks):
        block_designation = f"Block {i + 1}"
        for line in block:
            if "COMPUTE MTU" in line:
                try:
                    mtu_value = int(line.split("COMPUTE MTU")[1].strip())
                    block_designation = f"MTU {mtu_value} packets"
                    break
                except ValueError:
                    pass

        flight_starts = [
            idx for idx, line in enumerate(block)
            if "COMPUTE START OF FLIGHT" in line
        ]

        capture_counts = []
        if not flight_starts:
            capture_counts.append("0")
        else:
            for j, start_index in enumerate(flight_starts):
                end_index = flight_starts[j + 1] if j + 1 < len(
                    flight_starts) else len(block)
                sub_block = block[start_index:end_index]

                capture_count = sum(1 for line in sub_block
                                    if "COMPUTE CAPTURE" in line)
                capture_counts.append(str(capture_count))

        print(f"{block_designation} {'-'.join(capture_counts)}")


def main():
    """
    Main function to parse arguments and run the analysis.
    """
    parser = argparse.ArgumentParser(
        description=
        "Analyzes a log file to count capture events within flights.")
    parser.add_argument("logfile", help="Path to the log file.")
    args = parser.parse_args()

    try:
        with open(args.logfile, 'r') as f:
            log_content = f.read()
        analyze_log(log_content)
    except FileNotFoundError:
        print(f"Error: Log file not found at '{args.logfile}'")
    except Exception as e:
        print(f"An error occurred: {e}")


if __name__ == "__main__":
    main()
