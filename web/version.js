// Order versions such as 0.5.3 and 0.6.0-beta.2: negative if a is older.
export function compareVersions(a, b) {
  const split = (version) => {
    const [release, ...rest] = String(version).split("-");
    return [release.split("."), rest.length ? rest.join("-").split(".") : []];
  };
  const parts = (x, y) => {
    for (let i = 0; i < Math.max(x.length, y.length); i++) {
      if (x[i] === undefined) return -1;
      if (y[i] === undefined) return 1;
      const order = x[i].localeCompare(y[i], "en", { numeric: true });
      if (order) return order;
    }
    return 0;
  };
  const [releaseA, betaA] = split(a);
  const [releaseB, betaB] = split(b);
  // A release comes after its own betas.
  return parts(releaseA, releaseB) ||
    (!betaA.length || !betaB.length ? betaB.length - betaA.length : parts(betaA, betaB));
}
