using System;
using System.Collections.Immutable;

namespace Blunder.Analyzers.Generators
{
    /// <summary>
    /// Value-equatable wrapper around <see cref="ImmutableArray{T}"/> for Roslyn
    /// incremental generator caching.
    /// </summary>
    internal readonly struct EquatableArray<T> : IEquatable<EquatableArray<T>>
        where T : IEquatable<T>
    {
        public static readonly EquatableArray<T> Empty = new EquatableArray<T>(ImmutableArray<T>.Empty);

        private readonly ImmutableArray<T> _array;

        public EquatableArray(ImmutableArray<T> array)
        {
            _array = array.IsDefault ? ImmutableArray<T>.Empty : array;
        }

        public ImmutableArray<T> Items => _array.IsDefault ? ImmutableArray<T>.Empty : _array;

        public int Length => Items.Length;

        public bool IsEmpty => Items.IsEmpty;

        public bool Equals(EquatableArray<T> other)
        {
            ImmutableArray<T> a = Items;
            ImmutableArray<T> b = other.Items;
            if (a.Length != b.Length)
            {
                return false;
            }

            for (int i = 0; i < a.Length; i++)
            {
                if (!a[i].Equals(b[i]))
                {
                    return false;
                }
            }

            return true;
        }

        public override bool Equals(object? obj) =>
            obj is EquatableArray<T> other && Equals(other);

        public override int GetHashCode()
        {
            ImmutableArray<T> a = Items;
            unchecked
            {
                int hash = 17;
                for (int i = 0; i < a.Length; i++)
                {
                    hash = (hash * 31) + a[i].GetHashCode();
                }

                return hash;
            }
        }

        public static bool operator ==(EquatableArray<T> left, EquatableArray<T> right) =>
            left.Equals(right);

        public static bool operator !=(EquatableArray<T> left, EquatableArray<T> right) =>
            !left.Equals(right);
    }
}
