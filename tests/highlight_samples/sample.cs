using System;
#region Names
namespace Sample {
    /// <summary>A comment</summary>
    [Serializable]
    public sealed class Box<T> : IDisposable where T : class {
        private readonly string path = @"C:\dir ""x""";
        public int Count { get; set; } = 0xFF;
        public async Task Run() { var s = $"text {Count:x}"; await other; char c = '\n'; }
    }
}
#endregion
