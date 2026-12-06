// Guest drive paths are independent of the host platform's path syntax.
export function windowsPath(input: string, directory?: string) {
  let path = input.replaceAll("/", "\\");
  if (path.startsWith("\\\\") || path.includes("\0"))
    throw Error("Unsupported Windows path: " + input);
  if (!/^[A-Za-z]:\\/.test(path)) {
    if (!directory || path.includes(":"))
      throw Error("Expected an absolute drive path: " + input);
    path = path.startsWith("\\")
      ? directory.slice(0, 2) + path
      : directory + "\\" + path;
  }
  const parts = [];
  for (const part of path.slice(3).split("\\")) {
    if (part === "..") parts.pop();
    else if (part && part !== ".") parts.push(part);
  }
  return path[0].toUpperCase() + ":\\" + parts.join("\\");
}
