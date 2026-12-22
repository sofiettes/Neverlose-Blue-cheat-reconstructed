export type Game = 'cs2-csgo_legacy' | 'csgo';
export type View = 'boot' | 'launcher' | 'details' | 'closingDetails' | 'launching';
export type InstalledGames = {
  cs2_legacy_branch: boolean;
  csgo_standalone: boolean;
};
export type ConfigEntry = {
  entry_id: number;
  name: string;
};
export type LauncherVersion = {
  tag: string;
  name: string;
  changelog: string;
  updated_at: string;
  url: string;
  assets: LauncherAsset[];
};
export type LauncherAsset = {
  name: string;
  url: string;
  size: number;
};

export type LauncherTheme = {
  source: string;
  variables: Record<string, string>;
};

export type LauncherSettings = {
  username: string;
  avatar_data_url: string | null;
  selected_config_id: number | null;
  configs: ConfigEntry[];
};

export type LauncherGitMetadata = {
  releases: LauncherVersion[];
  nightlies: LauncherVersion[];
};
