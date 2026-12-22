package java.util.concurrent;

import java.util.AbstractSet;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.Iterator;
import java.util.Map;
import java.util.Set;
import java.util.function.BiFunction;
import java.util.function.Function;

/** A HashMap behind one lock. Iterators walk a snapshot, so changes never break them. */
public class ConcurrentHashMap<K, V> extends HashMap<K, V> implements ConcurrentMap<K, V> {
    public ConcurrentHashMap() {}
    public ConcurrentHashMap(int capacity) { super(capacity); }
    public ConcurrentHashMap(Map<? extends K, ? extends V> m) { super(m); }

    public synchronized boolean containsKey(Object key) { return super.containsKey(key); }
    public synchronized boolean containsValue(Object value) { return super.containsValue(value); }
    public synchronized V get(Object key) { return super.get(key); }
    public synchronized V put(K key, V value) {
        if (key == null || value == null) throw new NullPointerException();
        return super.put(key, value);
    }
    public synchronized V remove(Object key) { return super.remove(key); }
    public synchronized void clear() { super.clear(); }
    public synchronized V putIfAbsent(K key, V value) { V old = get(key); return old != null ? old : put(key, value); }
    public synchronized boolean remove(Object key, Object value) {
        V old = get(key);
        if (old == null || !old.equals(value)) return false;
        remove(key);
        return true;
    }
    public synchronized V replace(K key, V value) { return containsKey(key) ? put(key, value) : null; }
    public synchronized boolean replace(K key, V old, V value) {
        V current = get(key);
        if (current == null || !current.equals(old)) return false;
        put(key, value);
        return true;
    }
    public synchronized V computeIfAbsent(K key, Function<? super K, ? extends V> f) { return super.computeIfAbsent(key, f); }
    public synchronized V computeIfPresent(K key, BiFunction<? super K, ? super V, ? extends V> f) { return super.computeIfPresent(key, f); }
    public synchronized V compute(K key, BiFunction<? super K, ? super V, ? extends V> f) { return super.compute(key, f); }
    public synchronized V merge(K key, V value, BiFunction<? super V, ? super V, ? extends V> f) { return super.merge(key, value, f); }

    private synchronized ArrayList<Map.Entry<K, V>> snapshot() { return new ArrayList<Map.Entry<K, V>>(super.entrySet()); }

    /** keySet() and values() are built on this one's iterator. */
    public Set<Map.Entry<K, V>> entrySet() {
        return new AbstractSet<Map.Entry<K, V>>() {
            public int size() { return ConcurrentHashMap.this.size(); }
            public void clear() { ConcurrentHashMap.this.clear(); }
            public Iterator<Map.Entry<K, V>> iterator() {
                final Iterator<Map.Entry<K, V>> it = snapshot().iterator();
                return new Iterator<Map.Entry<K, V>>() {
                    private Map.Entry<K, V> last;
                    public boolean hasNext() { return it.hasNext(); }
                    public Map.Entry<K, V> next() { return last = it.next(); }
                    public void remove() {
                        if (last == null) throw new IllegalStateException();
                        ConcurrentHashMap.this.remove(last.getKey());
                        last = null;
                    }
                };
            }
        };
    }
}
